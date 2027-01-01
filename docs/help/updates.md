# Updates and rollback

Every change to the system is a new generation, and the previous one stays available.

## Choose: What happened?

### I want to update

Open the menu and choose **Update**, or run:

```sh
doas daemonarchy-pkg upgrade
```

### I want to see the plan first

These show what would change and stop:

```sh
daemonarchy-pkg plan install NAME
doas daemonarchy-pkg install -n NAME
```

### An update broke something

Go back to the generation before the current one:

```sh
doas daemonarchy-pkg rollback
```

To choose a particular one, list them first:

```sh
daemonarchy-pkg generations
doas daemonarchy-pkg rollback --to N
daemonarchy-pkg verify
```

### The machine no longer starts properly

Restart and pick an earlier generation in the boot menu.

### I changed or deleted one of my own files

Open **System > Daemonarchy Tools > Restore Files**. Your home folder is snapshotted hourly and daily. A system rollback does not change your files.

### The disk is filling up with old generations

```sh
doas daemonarchy-pkg gc --keep 3
```
