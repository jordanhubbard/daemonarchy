-- Exercise the Raspberry Pi USB-first loader hook with the loader's C
-- interfaces stubbed: run as `lua5.4 tests/loader-usb-first.lua` from the
-- repository root. This is not a native boot.
local files, chained, keys, env, uefi, clock

local function reset(layout)
	files, chained, keys, env, uefi, clock = layout or {}, {}, 0, {}, true, 0
end

lfs = { attributes = function(path, what)
	assert(what == "mode")
	if files[path] == "error" then
		error("device read failed")
	end
	return files[path]
end }
loader = {
	getenv = function(name) return env[name] end,
	time = function() return clock end,
	delay = function(usec) clock = clock + usec / 1000000 end,
	perform = function(command) chained[#chained + 1] = command; return 1 end,
}
local real_io = io
io = setmetatable({
	ischar = function() return keys > 0 end,
	getchar = function() keys = keys - 1; return 13 end,
}, { __index = real_io })
package.loaded.core = { isUEFIBoot = function() return uefi end }
local printed = {}
print = function(text) printed[#printed + 1] = text end
package.path = "overlay/usr/local/share/daemonarchy-installer/?.lua;" .. package.path
-- The loader's Lua has no table library.
local real_table = table
table = nil
local usbfirst = require("usb-first")

-- A Daemonarchy hybrid ISO stick: the loader sees one ISO 9660 filesystem
-- on the whole disk and no partitions (Pi 4 probe, 2026-12-16).
local function isoStick(unit)
	files["disk" .. unit .. ":/"] = "directory"
	files["disk" .. unit .. ":/boot/loader.efi"] = "file"
end
local function stick(unit)
	local esp = "disk" .. unit .. "p1:"
	files[esp .. "/RPI_EFI.fd"] = "file"
	files[esp .. "/EFI/BOOT/BOOTAA64.EFI"] = "file"
end
local function installed(unit)
	stick(unit)
	files["disk" .. unit .. "p1:/EFI/FreeBSD"] = "directory"
end

-- The installed SD card alone: no stick, no chain, no delay.
reset(); installed(0)
assert(usbfirst.findStick() == nil)
usbfirst.run()
assert(#chained == 0 and clock == 0)

-- Installed SD card and an installer stick: the stick starts after the wait.
reset(); installed(0); stick(1)
assert(usbfirst.findStick() == "disk1p1:/EFI/BOOT/BOOTAA64.EFI")
usbfirst.run()
assert(chained[1] == "chain disk1p1:/EFI/BOOT/BOOTAA64.EFI", tostring(chained[1]))
assert(clock >= usbfirst.wait_seconds)

-- The installed SD card and a hybrid ISO installer stick, as the Pi 4 loader
-- reports them: the stick's own loader starts, named through the EFI
-- partition so chain gives it a boot device.
reset(); installed(0); env.currdev = "zfs:zroot/ROOT/default:"; isoStick(1)
usbfirst.run()
assert(chained[1] == "chain disk1p1:/boot/loader.efi", tostring(chained[1]))

-- The disk the loader started from is never chained.
reset(); isoStick(0); env.currdev = "disk0p2:"
assert(usbfirst.findStick() == nil)
reset(); isoStick(0); isoStick(1); env.currdev = "disk0:"
assert(usbfirst.findStick() == "disk1p1:/boot/loader.efi")

-- A disk that cannot be read does not stop the search or the boot.
reset(); installed(0); files["disk1:/boot/loader.efi"] = "error"
files["disk1p1:/RPI_EFI.fd"] = "error"; isoStick(2)
assert(usbfirst.findStick() == "disk2p1:/boot/loader.efi")

-- A key press keeps the installed system.
reset(); installed(0); stick(2); keys = 1
usbfirst.run()
assert(#chained == 0)

-- Another installed system (EFI/FreeBSD present) is never chained, so two
-- installed systems cannot hand the boot back and forth.
reset(); installed(0); installed(1)
assert(usbfirst.findStick() == nil)

-- A disk without Pi firmware, or without the removable-media loader, is skipped.
reset(); installed(0)
files["disk1p1:/EFI/BOOT/BOOTAA64.EFI"] = "file"
files["disk2p1:/RPI_EFI.fd"] = "file"
assert(usbfirst.findStick() == nil)

-- loader.conf daemonarchy_usb_first="NO" and non-UEFI boots do nothing.
reset(); installed(0); stick(1); env.daemonarchy_usb_first = "NO"
usbfirst.run()
assert(#chained == 0)
reset(); installed(0); stick(1); uefi = false
usbfirst.run()
assert(#chained == 0)

table = real_table

-- The installer's local.lua line loads the hook through the loader's require.
local installer = real_io.open("overlay/usr/local/libexec/daemonarchy-installer/install"):read("a")
assert(installer:find('require("usb-first").run()', 1, true))
assert(installer:find('cp "$ISO_SHARE/usb-first.lua" "$TARGET/boot/lua/"', 1, true))

real_io.write("PASS: a present USB stick starts before the installed Pi system; keys, opt-out and installed disks are respected; hybrid ISO sticks chain their own loader\n")
