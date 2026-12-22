// SPDX-License-Identifier: BSD-2-Clause
// Minimal JSON value, parser and serializer for davisual (C++17, no dependencies).
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace davisual_util {

class Json {
 public:
  enum Type { Null, Bool, Int, Double, String, Array, Object };
  using Arr = std::vector<Json>;
  using Obj = std::map<std::string, Json>;

  Json() : t_(Null) {}
  Json(std::nullptr_t) : t_(Null) {}
  Json(bool b) : t_(Bool), i_(b) {}
  Json(int i) : t_(Int), i_(i) {}
  Json(long i) : t_(Int), i_(i) {}
  Json(long long i) : t_(Int), i_(i) {}
  Json(unsigned long i) : t_(Int), i_(static_cast<long long>(i)) {}
  Json(double d) : t_(Double), d_(d) {}
  Json(const char* s) : t_(String), s_(s) {}
  Json(std::string s) : t_(String), s_(std::move(s)) {}
  Json(Arr a) : t_(Array), a_(std::move(a)) {}
  Json(Obj o) : t_(Object), o_(std::move(o)) {}

  static Json array() { return Json(Arr{}); }
  static Json object() { return Json(Obj{}); }

  Type type() const { return t_; }
  bool is_null() const { return t_ == Null; }
  bool is_bool() const { return t_ == Bool; }
  bool is_int() const { return t_ == Int; }
  bool is_number() const { return t_ == Int || t_ == Double; }
  bool is_string() const { return t_ == String; }
  bool is_array() const { return t_ == Array; }
  bool is_object() const { return t_ == Object; }

  bool as_bool(bool dflt = false) const { return t_ == Bool ? i_ != 0 : dflt; }
  long long as_int(long long dflt = 0) const { return t_ == Int ? i_ : t_ == Double ? static_cast<long long>(d_) : dflt; }
  double as_double(double dflt = 0) const { return t_ == Double ? d_ : t_ == Int ? static_cast<double>(i_) : dflt; }
  const std::string& as_string() const { return s_; }
  std::string str(const std::string& dflt = "") const { return t_ == String ? s_ : dflt; }
  const Arr& arr() const { return a_; }
  Arr& arr() { return a_; }
  const Obj& obj() const { return o_; }
  Obj& obj() { return o_; }

  // Object access: operator[] inserts; get() returns Null for a missing key.
  Json& operator[](const std::string& k) {
    if (t_ != Object) { *this = object(); }
    return o_[k];
  }
  const Json& get(const std::string& k) const {
    static const Json null;
    if (t_ != Object) return null;
    auto it = o_.find(k);
    return it == o_.end() ? null : it->second;
  }
  bool has(const std::string& k) const { return t_ == Object && o_.count(k) != 0; }
  void push(Json v) {
    if (t_ != Array) { *this = array(); }
    a_.push_back(std::move(v));
  }

  std::string dump() const;
  // Returns false and sets *err on a syntax error. Depth and size are bounded.
  static bool parse(const std::string& text, Json* out, std::string* err);

 private:
  void dump_to(std::string* out) const;
  Type t_;
  long long i_ = 0;
  double d_ = 0;
  std::string s_;
  Arr a_;
  Obj o_;
};

}  // namespace davisual_util
