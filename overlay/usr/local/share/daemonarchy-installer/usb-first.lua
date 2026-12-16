-- SPDX-License-Identifier: BSD-2-Clause
--
-- Raspberry Pi: a USB stick that is present when the Pi starts boots before
-- the installed system, so an installer or hardware trace stick always works
-- without touching the SD card. Remove the stick to boot the installed system.
--
-- The Pi UEFI keeps its boot order inside RPI_EFI.fd on the medium it started
-- from and does not accept variable writes from a running system, so the
-- installed loader makes the choice instead. It chains to the first other disk
-- whose EFI partition carries Pi UEFI firmware and a removable-media loader but
-- no installed FreeBSD loader (EFI/FreeBSD), which every installed system has,
-- so two installed systems never hand the boot back and forth.
--
-- daemonarchy_usb_first="NO" in loader.conf turns this off.

local core = require("core")

local usbfirst = {}

usbfirst.wait_seconds = 5
usbfirst.max_disks = 16

local function mode(path)
	return lfs.attributes(path, "mode")
end

-- The EFI partition of the first bootable stick, such as "disk1p1:", or nil.
function usbfirst.findStick()
	for unit = 0, usbfirst.max_disks - 1 do
		local esp = "disk" .. unit .. "p1:"
		if mode(esp .. "/RPI_EFI.fd") == "file" and
		    mode(esp .. "/EFI/BOOT/BOOTAA64.EFI") == "file" and
		    mode(esp .. "/EFI/FreeBSD") == nil then
			return esp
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
	local esp = usbfirst.findStick()
	if esp == nil then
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
	loader.perform("chain " .. esp .. "/EFI/BOOT/BOOTAA64.EFI")
	print("The USB stick could not be started. Starting the installed system.")
	return false
end

return usbfirst
