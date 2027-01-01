# Install Daemonarchy

You need a 64-bit x86 PC with UEFI firmware, a USB stick of 4 GB or more (it is erased), a disk or free region of 40 GB or more, and a network
connection during installation.

## Make the installer stick

Build the image on a native amd64 worker:

```sh
bazel build --config=freebsd-amd64 //release:installer_image_amd64_base
```

## Choose: Which computer are you writing the stick from?

### Linux

Find the stick with `lsblk`, then copy the image to the whole device (here `/dev/sdb`):

```sh
sudo dd if=installer_image_amd64_base.img of=/dev/sdb bs=1M status=progress conv=fsync
```

### macOS

Find the stick with `diskutil list`, then copy the image to the whole device (here `/dev/disk4`):

```sh
diskutil unmountDisk /dev/disk4
sudo dd if=installer_image_amd64_base.img of=/dev/rdisk4 bs=1m
```

`dd` overwrites whatever you point it at. Check the device name twice.

## Boot and install

1. Boot from the stick in UEFI mode. The boot menu key is often F12, F11, F10 or Esc; on a Mac, hold Option.
2. Turn Secure Boot off, or enroll the project certificate first.
3. Answer the installer's questions: keyboard, your account, network, remote access and storage.
4. Check the summary and confirm. Nothing is written to a disk before you confirm.
5. Wait for the screen that says the installation succeeded, then remove the stick and restart.

Next: [your first login and the desktop](desktop.md).
