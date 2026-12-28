#!/bin/sh
# Build from source, install to /usr/local and start the runit service.
#   ./install.sh            install
#   ./install.sh uninstall  stop the service and remove everything
# Run as your normal user; it calls sudo where needed.
set -eu
cd "$(dirname "$0")"
name=hp-mute-leds
link=/var/service/$name

if xbps-query "$name" >/dev/null 2>&1; then
	echo "the $name package is installed; remove it first: sudo xbps-remove $name" >&2
	exit 1
fi

if [ "${1:-}" = uninstall ]; then
	if [ -L "$link" ]; then
		sudo sv down "$name" || true
		sudo rm "$link"
	fi
	sudo make uninstall
	exit 0
elif [ $# -gt 0 ]; then
	echo "usage: $0 [uninstall]" >&2
	exit 2
fi

if ! pkg-config --exists libpulse 2>/dev/null; then
	sudo xbps-install -S base-devel pulseaudio-devel
fi
make
sudo make install
if [ -L "$link" ]; then
	sudo sv restart "$name"
else
	sudo ln -s "/etc/sv/$name" "$link"
fi
echo "Installed. Check it with: sudo sv status $name"
