#!/usr/bin/ruby
ls = `ls -l /dev/disk/by-path/`
if ls =~ /(pci-.*-usb-.*-scsi-.*-part1)/ then
	puts $1
end
