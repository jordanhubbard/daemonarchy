-- SPDX-License-Identifier: BSD-2-Clause
--
-- Raspberry Pi: a USB stick that is present when the Pi starts boots before
-- the installed system, so an installer or hardware trace stick always works
-- without touching the SD card. Remove the stick to boot the installed system.
--
-- The Pi UEFI keeps its boot order inside RPI_EFI.fd on the medium it started
-- from and does not accept variable writes from a running system, so the
-- installed loader makes the choice instead.
--
-- Daemonarchy sticks are hybrid ISO images. The loader's partition code finds
-- the ISO 9660 volume before the GPT, so the whole stick reads as one
-- filesystem ("disk1:") and its EFI partition is not visible. A filesystem
-- that starts at the beginning of a disk only exists on such media: an
-- installed system always lives in a partition. The hook chains to the stick's
-- own /boot/loader.efi, named through partition 1 ("disk1p1:"): on an ISO disk
-- every partition name reads the whole-disk ISO, and chain hands the started
-- loader the firmware handle of the partition with that number, the stick's
-- EFI partition. Named "disk1:", chain matches no partition handle, the
-- started loader gets no boot device and the Pi UEFI stops with a
-- Synchronous Exception (Pi 4, 2026-12-16). A plain GPT stick whose EFI partition carries Pi UEFI
-- firmware and a removable-media loader, but no installed FreeBSD loader
-- (EFI/FreeBSD), is also accepted. The disk the loader started from is never
-- chosen, so two installed systems never hand the boot back and forth.
--
-- daemonarchy_usb_first="NO" in loader.conf turns this off.
--
-- This file runs before the boot menu: it must never raise an error. The
-- loader's Lua has no table library and the kernel drops environment values
-- longer than 128 bytes.

local core = require("core")

local usbfirst = {}

usbfirst.wait_seconds = 5
usbfirst.max_disks = 16

-- The type of path ("file", "directory") or nil, also when the device
-- cannot be read.
local function mode(path)
	local ok, kind = pcall(lfs.attributes, path, "mode")
	if ok then
		return kind
	end
	return nil
end

-- The unit of the disk the loader started from, or nil for ZFS and others.
local function bootUnit()
	local currdev = loader.getenv("currdev") or ""
	return tonumber(string.match(currdev, "^disk(%d+)"))
end

-- The loader to chain on the first bootable stick, such as
-- "disk1p1:/boot/loader.efi", or nil.
function usbfirst.findStick()
	local skip = bootUnit()
	for unit = 0, usbfirst.max_disks - 1 do
		if unit ~= skip then
			local esp = "disk" .. unit .. "p1:"
			if mode("disk" .. unit .. ":/boot/loader.efi") == "file" then
				return esp .. "/boot/loader.efi"
			end
			if mode(esp .. "/RPI_EFI.fd") == "file" and
			    mode(esp .. "/EFI/BOOT/BOOTAA64.EFI") == "file" and
			    mode(esp .. "/EFI/FreeBSD") == nil then
				return esp .. "/EFI/BOOT/BOOTAA64.EFI"
			end
		end
	end
	return nil
end

-- True when a key was pressed before the wait ended.
function usbfirst.keyPressed(seconds)
	local endtime = loader.time() + seconds
	while loader.time() < endtime do
		if io.ischar() then
			io.getchar()
			return true
		end
		loader.delay(50000)
	end
	return false
end

function usbfirst.run()
	if not core.isUEFIBoot() or loader.getenv("daemonarchy_usb_first") == "NO" then
		return false
	end
	local image = usbfirst.findStick()
	if image == nil then
		return false
	end
	print("A bootable USB stick is inserted. Starting it in " ..
	    usbfirst.wait_seconds .. " seconds.")
	print("Press any key to start the installed system instead.")
	if usbfirst.keyPressed(usbfirst.wait_seconds) then
		print("Starting the installed system.")
		return false
	end
	-- chain returns only when the stick's loader could not be started.
	loader.perform("chain " .. image)
	print("The USB stick could not be started. Starting the installed system.")
	return false
end

return usbfirst
