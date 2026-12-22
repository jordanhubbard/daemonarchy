// The window of daemonarchy-pkg (GTK 4): a sidebar of views (Browse, Installed, Updates, Queue, Repositories), a search field, the
// list of applications, a detail pane, and a sheet that shows the plan and then the progress of the privileged helper. It only draws
// the model of pkgui.h and calls it; nothing here decides what a plan is or what is installed.
//
// Built only where GTK 4 is available (see BUILD.bazel and gui/build-host.sh). `daemonarchy-pkg-gui --selftest` builds the window,
// runs the main loop briefly and exits 0: what a headless check (Xvfb or the Broadway backend) drives.
#include <gtk/gtk.h>

#include <memory>
#include <string>

#include "http.h"
#include "pkgcmd.h"
#include "pkgui.h"

using namespace dnix;

namespace {

struct App {
  GtkApplication *app = nullptr;
  GtkWidget *win = nullptr, *sidebar = nullptr, *search = nullptr, *list = nullptr, *detail_box = nullptr, *stack = nullptr,
            *status = nullptr, *queue_btn = nullptr, *plan_text = nullptr, *run_btn = nullptr, *progress = nullptr,
            *progress_label = nullptr, *log_text = nullptr, *cancel_btn = nullptr, *repo_label = nullptr;
  std::shared_ptr<Browser> browser;
  View view = View::Browse;
  std::string query, selected, root;
  std::vector<Plan> plans;
  size_t plan_index = 0;
  Progress prog;
  std::unique_ptr<Child> child;
  guint timer = 0;
  bool selftest = false;
  std::string helper = "/usr/libexec/daemonarchy-pkg-helper";
  std::vector<std::string> extra;   // only for tests of an unprivileged helper: --root, --arch
};

App g;

GtkWidget *label(const std::string &text, const char *css = nullptr, bool wrap = false) {
  GtkWidget *l = gtk_label_new(text.c_str());
  gtk_label_set_xalign(GTK_LABEL(l), 0);
  gtk_label_set_wrap(GTK_LABEL(l), wrap);
  if (css) gtk_widget_add_css_class(l, css);
  return l;
}

GtkWidget *chip(const std::string &kind) {
  GtkWidget *l = gtk_label_new(chip_text(kind).c_str());
  gtk_widget_add_css_class(l, "chip");
  gtk_widget_add_css_class(l, ("chip-" + kind).c_str());
  gtk_widget_set_valign(l, GTK_ALIGN_CENTER);
  return l;
}

void clear_children(GtkWidget *box) {
  while (GtkWidget *c = gtk_widget_get_first_child(box)) gtk_box_remove(GTK_BOX(box), c);
}

void set_status(const std::string &s) { gtk_label_set_text(GTK_LABEL(g.status), s.c_str()); }
void refresh_all();

// ---- loading, on a worker thread: the sources may be a network away

struct Loaded {
  std::shared_ptr<Browser> browser;
  std::string error;
};

void load_thread(GTask *task, gpointer, gpointer, GCancellable *) {
  auto *out = new Loaded;
  try {
    PkgOptions o;
    o.root = g.root;
    RepoConfig cfg = effective_config(o);
    std::vector<Installed> have;
    try { have = installed_apps(g.root); } catch (const std::exception &) {}
    Catalog cat;
    if (cfg.sources.empty()) {
      out->error = "No sources are configured: list them in /etc/daemonarchy/repos.json";
    } else {
      try {
        Keys keys = Keys::parse(cfg.keys);
        if (!cfg.cafile.empty()) set_ca_file(cfg.cafile);
        Sources src(cfg.sources);
        cat = read_catalog(src, keys, cfg.allow_unsigned_dev, native_arch());
      } catch (const std::exception &e) {
        out->error = std::string("The catalog could not be read: ") + e.what();
      }
    }
    out->browser = std::make_shared<Browser>(cat, have, cfg, g.root);
  } catch (const std::exception &e) {
    out->error = e.what();
  }
  g_task_return_pointer(task, out, [](gpointer p) { delete (Loaded *)p; });
}

void load_done(GObject *, GAsyncResult *res, gpointer) {
  Loaded *l = (Loaded *)g_task_propagate_pointer(G_TASK(res), nullptr);
  if (!l) return;
  g.browser = l->browser;
  set_status(l->error);
  delete l;
  refresh_all();
}

void reload() {
  set_status("Loading...");
  GTask *t = g_task_new(nullptr, nullptr, load_done, nullptr);
  g_task_run_in_thread(t, load_thread);
  g_object_unref(t);
}

// ---- views

void show_detail(const std::string &name);

void on_row_selected(GtkListBox *, GtkListBoxRow *row, gpointer) {
  if (!row) return;
  const char *n = (const char *)g_object_get_data(G_OBJECT(row), "name");
  if (n) { g.selected = n; show_detail(n); }
}

void fill_list() {
  GtkListBox *lb = GTK_LIST_BOX(g.list);
  while (GtkWidget *c = gtk_widget_get_first_child(g.list)) gtk_list_box_remove(lb, c);
  if (!g.browser) return;
  if (g.view == View::Repositories) {
    for (auto &l : g.browser->repository_lines()) gtk_list_box_append(lb, label(l));
    return;
  }
  size_t total = 0;
  for (auto &r : g.browser->rows(g.view, g.query, 300, &total)) {
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2), *top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *name = label(r.name);
    gtk_widget_set_hexpand(name, TRUE);
    gtk_box_append(GTK_BOX(top), name);
    gtk_box_append(GTK_BOX(top), label(r.version, "dim"));
    gtk_box_append(GTK_BOX(top), chip(r.badge));
    gtk_box_append(GTK_BOX(row), top);
    gtk_box_append(GTK_BOX(row), label(r.comment, "dim"));
    GtkWidget *lr = gtk_list_box_row_new();
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(lr), row);
    g_object_set_data_full(G_OBJECT(lr), "name", g_strdup(r.name.c_str()), g_free);
    gtk_list_box_append(lb, lr);
  }
  if (total == 0) gtk_list_box_append(lb, label(g.view == View::Updates ? "Everything is up to date" : "Nothing matches"));
}

void update_queue_button() {
  size_t n = g.browser ? g.browser->queue().size() : 0;
  std::string t = n ? "Review " + std::to_string(n) + " change" + (n == 1 ? "" : "s") : "No changes queued";
  gtk_button_set_label(GTK_BUTTON(g.queue_btn), t.c_str());
  gtk_widget_set_sensitive(g.queue_btn, n > 0);
}

void queue_action(const char *action) {
  if (!g.browser || g.selected.empty()) return;
  g.browser->enqueue(action, g.selected);
  update_queue_button();
  show_detail(g.selected);
}

void show_detail(const std::string &name) {
  clear_children(g.detail_box);
  if (!g.browser) return;
  auto d = g.browser->detail(name);
  if (!d) return;
  gtk_box_append(GTK_BOX(g.detail_box), label(d->name, "title-2"));
  gtk_box_append(GTK_BOX(g.detail_box), label(d->comment, nullptr, true));
  if (!d->note.empty()) gtk_box_append(GTK_BOX(g.detail_box), label(d->note, "dim", true));
  std::string v = d->installed_version.empty() ? "Version " + d->version : "Installed " + d->installed_version + (d->version != d->installed_version ? ", available " + d->version : "");
  gtk_box_append(GTK_BOX(g.detail_box), label(v, "dim"));
  for (auto &r : d->requires_) gtk_box_append(GTK_BOX(g.detail_box), label("Requires " + r, "dim"));
  gtk_box_append(GTK_BOX(g.detail_box), label(d->kind == "component" ? "Optional component" : "Optional application", "faint"));
  if (!d->unavailable.empty()) gtk_box_append(GTK_BOX(g.detail_box), label(d->unavailable, "dim", true));
  for (auto &q : g.browser->queue())
    if (q.name == name) gtk_box_append(GTK_BOX(g.detail_box), label("Queued: " + chip_text(q.action), "dim"));
  GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  for (auto &a : d->actions) {
    GtkWidget *b = gtk_button_new_with_label(chip_text(a).c_str());
    gtk_widget_add_css_class(b, a == "remove" ? "destructive-action" : "suggested-action");
    g_signal_connect_data(b, "clicked", G_CALLBACK(+[](GtkButton *, gpointer a) { queue_action((const char *)a); }), g_strdup(a.c_str()),
                          +[](gpointer p, GClosure *) { g_free(p); }, (GConnectFlags)0);
    gtk_box_append(GTK_BOX(bar), b);
  }
  if (!g.browser->queue().empty()) {
    GtkWidget *u = gtk_button_new_with_label("Remove from queue");
    g_signal_connect(u, "clicked", G_CALLBACK(+[](GtkButton *, gpointer) { g.browser->dequeue(g.selected); update_queue_button(); show_detail(g.selected); fill_list(); }), nullptr);
    gtk_box_append(GTK_BOX(bar), u);
  }
  gtk_box_append(GTK_BOX(g.detail_box), bar);
}

void refresh_all() {
  fill_list();
  update_queue_button();
  clear_children(g.detail_box);
  g.selected.clear();
}

// ---- the transaction sheet

void sheet_plan_text() {
  std::string t;
  for (auto &p : g.plans) t += p.text() + "\n";
  gtk_label_set_text(GTK_LABEL(g.plan_text), t.c_str());
}

void run_next();

gboolean poll_child(gpointer) {
  if (!g.child) return G_SOURCE_REMOVE;
  for (auto &l : g.child->read_lines()) {
    g.prog.feed(l);
  }
  int status = 0;
  bool done = g.child->finished(&status);
  if (done) g.prog.finish_process(status);
  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g.progress), g.prog.fraction());
  gtk_label_set_text(GTK_LABEL(g.progress_label), g.prog.text().c_str());
  std::string log;
  for (size_t i = g.prog.log.size() > 200 ? g.prog.log.size() - 200 : 0; i < g.prog.log.size(); i++) log += g.prog.log[i] + "\n";
  gtk_label_set_text(GTK_LABEL(g.log_text), log.c_str());
  if (!done) return G_SOURCE_CONTINUE;
  g.child.reset();
  g.timer = 0;
  if (g.prog.state == "done" && g.plan_index + 1 < g.plans.size()) {
    g.plan_index++;
    run_next();
    return G_SOURCE_REMOVE;
  }
  gtk_widget_set_visible(g.cancel_btn, FALSE);
  gtk_button_set_label(GTK_BUTTON(g.run_btn), g.prog.state == "done" ? "Close" : "Review again");
  gtk_widget_set_sensitive(g.run_btn, TRUE);
  g_object_set_data(G_OBJECT(g.run_btn), "finished", GINT_TO_POINTER(1));
  if (g.prog.state == "done") { g.browser->clear_queue(); reload(); }
  return G_SOURCE_REMOVE;
}

void run_next() {
  const Plan &p = g.plans[g.plan_index];
  g.prog.begin((int)p.items.size());
  g.child = std::make_unique<Child>();
  std::string err;
  if (!g.child->start(helper_argv(p, g.helper, default_elevate(), g.extra), &err)) {
    g.prog.state = "failed";
    g.prog.detail = err;
    gtk_label_set_text(GTK_LABEL(g.progress_label), g.prog.text().c_str());
    g.child.reset();
    return;
  }
  g.timer = g_timeout_add(50, poll_child, nullptr);
}

void on_review() {
  if (!g.browser) return;
  g.plans = g.browser->plans();
  g.plan_index = 0;
  bool runnable = !g.plans.empty();
  for (auto &p : g.plans) runnable = runnable && p.problems.empty() && !p.items.empty();
  sheet_plan_text();
  gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g.progress), 0);
  gtk_label_set_text(GTK_LABEL(g.progress_label), "");
  gtk_label_set_text(GTK_LABEL(g.log_text), "");
  gtk_button_set_label(GTK_BUTTON(g.run_btn), "Apply changes");
  gtk_widget_set_sensitive(g.run_btn, runnable);
  gtk_widget_set_visible(g.cancel_btn, TRUE);
  g_object_set_data(G_OBJECT(g.run_btn), "finished", nullptr);
  gtk_stack_set_visible_child_name(GTK_STACK(g.stack), "sheet");
}

void on_run() {
  if (g_object_get_data(G_OBJECT(g.run_btn), "finished")) {
    if (g.prog.state != "done") { on_review(); return; }
    gtk_stack_set_visible_child_name(GTK_STACK(g.stack), "browse");
    return;
  }
  gtk_widget_set_sensitive(g.run_btn, FALSE);
  run_next();
}

void on_cancel() {
  if (g.child) { g.child->terminate(); return; }
  gtk_stack_set_visible_child_name(GTK_STACK(g.stack), "browse");
}

// ---- window

void on_sidebar(GtkListBox *, GtkListBoxRow *row, gpointer) {
  if (!row) return;
  g.view = (View)gtk_list_box_row_get_index(row);
  fill_list();
  clear_children(g.detail_box);
}

void activate(GtkApplication *app, gpointer) {
  GtkCssProvider *css = gtk_css_provider_new();
  gtk_css_provider_load_from_string(css, theme_css().c_str());
  gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(css);

  g.win = gtk_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(g.win), "Packages");
  gtk_window_set_default_size(GTK_WINDOW(g.win), 1040, 680);
  gtk_widget_add_css_class(g.win, "background");

  GtkWidget *root = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  g.sidebar = gtk_list_box_new();
  gtk_widget_add_css_class(g.sidebar, "sidebar");
  gtk_widget_set_size_request(g.sidebar, 190, -1);
  for (View v : {View::Browse, View::Installed, View::Updates, View::Queue, View::Repositories})
    gtk_list_box_append(GTK_LIST_BOX(g.sidebar), label(view_name(v)));
  g_signal_connect(g.sidebar, "row-selected", G_CALLBACK(on_sidebar), nullptr);
  gtk_box_append(GTK_BOX(root), g.sidebar);

  g.stack = gtk_stack_new();
  gtk_widget_set_hexpand(g.stack, TRUE);

  GtkWidget *browse = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
  g.search = gtk_search_entry_new();
  gtk_widget_set_margin_top(g.search, 8);
  gtk_widget_set_margin_start(g.search, 8);
  gtk_widget_set_margin_end(g.search, 8);
  g_signal_connect(g.search, "search-changed", G_CALLBACK(+[](GtkSearchEntry *e, gpointer) { g.query = gtk_editable_get_text(GTK_EDITABLE(e)); fill_list(); }), nullptr);
  gtk_box_append(GTK_BOX(browse), g.search);
  GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
  gtk_widget_set_vexpand(paned, TRUE);
  g.list = gtk_list_box_new();
  gtk_widget_add_css_class(g.list, "content");
  g_signal_connect(g.list, "row-selected", G_CALLBACK(on_row_selected), nullptr);
  GtkWidget *sw = gtk_scrolled_window_new();
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), g.list);
  gtk_widget_set_size_request(sw, 460, -1);
  gtk_paned_set_start_child(GTK_PANED(paned), sw);
  g.detail_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_add_css_class(g.detail_box, "detail");
  gtk_widget_set_margin_start(g.detail_box, 12);
  gtk_widget_set_margin_end(g.detail_box, 12);
  gtk_paned_set_end_child(GTK_PANED(paned), g.detail_box);
  gtk_box_append(GTK_BOX(browse), paned);
  GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_set_margin_start(bar, 8);
  gtk_widget_set_margin_end(bar, 8);
  gtk_widget_set_margin_bottom(bar, 8);
  g.status = label("");
  gtk_widget_set_hexpand(g.status, TRUE);
  gtk_box_append(GTK_BOX(bar), g.status);
  g.queue_btn = gtk_button_new_with_label("No changes queued");
  g_signal_connect(g.queue_btn, "clicked", G_CALLBACK(+[](GtkButton *, gpointer) { on_review(); }), nullptr);
  gtk_box_append(GTK_BOX(bar), g.queue_btn);
  gtk_box_append(GTK_BOX(browse), bar);
  gtk_stack_add_named(GTK_STACK(g.stack), browse, "browse");

  GtkWidget *sheet = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_margin_top(sheet, 16); gtk_widget_set_margin_start(sheet, 16); gtk_widget_set_margin_end(sheet, 16); gtk_widget_set_margin_bottom(sheet, 16);
  gtk_box_append(GTK_BOX(sheet), label("Review the changes", "title-2"));
  g.plan_text = label("", nullptr, true);
  gtk_label_set_selectable(GTK_LABEL(g.plan_text), TRUE);
  gtk_box_append(GTK_BOX(sheet), g.plan_text);
  g.progress = gtk_progress_bar_new();
  gtk_box_append(GTK_BOX(sheet), g.progress);
  g.progress_label = label("");
  gtk_box_append(GTK_BOX(sheet), g.progress_label);
  g.log_text = label("", "faint", true);
  GtkWidget *lsw = gtk_scrolled_window_new();
  gtk_widget_set_vexpand(lsw, TRUE);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(lsw), g.log_text);
  gtk_box_append(GTK_BOX(sheet), lsw);
  GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  g.cancel_btn = gtk_button_new_with_label("Cancel");
  g_signal_connect(g.cancel_btn, "clicked", G_CALLBACK(+[](GtkButton *, gpointer) { on_cancel(); }), nullptr);
  g.run_btn = gtk_button_new_with_label("Apply changes");
  gtk_widget_add_css_class(g.run_btn, "suggested-action");
  g_signal_connect(g.run_btn, "clicked", G_CALLBACK(+[](GtkButton *, gpointer) { on_run(); }), nullptr);
  gtk_box_append(GTK_BOX(buttons), g.cancel_btn);
  gtk_box_append(GTK_BOX(buttons), g.run_btn);
  gtk_box_append(GTK_BOX(sheet), buttons);
  gtk_stack_add_named(GTK_STACK(g.stack), sheet, "sheet");
  gtk_box_append(GTK_BOX(root), g.stack);

  gtk_window_set_child(GTK_WINDOW(g.win), root);
  gtk_list_box_select_row(GTK_LIST_BOX(g.sidebar), gtk_list_box_get_row_at_index(GTK_LIST_BOX(g.sidebar), 0));
  gtk_window_present(GTK_WINDOW(g.win));
  reload();
  if (g.selftest) g_timeout_add(1500, +[](gpointer) -> gboolean { puts("window ok"); g_application_quit(G_APPLICATION(g.app)); return G_SOURCE_REMOVE; }, nullptr);
}

}  // namespace

int main(int argc, char **argv) {
  std::vector<char *> rest{argv[0]};
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--selftest") g.selftest = true;
    else if (a == "--root" && i + 1 < argc) { g.root = argv[++i]; g.extra.push_back("--root"); g.extra.push_back(g.root); }
    else if (a == "--helper" && i + 1 < argc) g.helper = argv[++i];
    else rest.push_back(argv[i]);
  }
  g.app = gtk_application_new("org.daemonarchy.Pkg", G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect(g.app, "activate", G_CALLBACK(activate), nullptr);
  int rc = g_application_run(G_APPLICATION(g.app), (int)rest.size(), rest.data());
  g_object_unref(g.app);
  return rc;
}
