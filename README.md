# hp-mute-leds

Makes the speaker and mic mute LEDs work on Linux on the HP Envy x360 14-fa0xxx
(Realtek ALC245, subsystem `103c:8c69`). It refuses to run on anything else.

PipeWire can mute devices in software, which the kernel never sees, so this is a
daemon rather than a kernel driver. It follows the default sink and source, and
restores the LEDs after the audio chip or the laptop sleeps.

## Install

On Void, from [void-packages-green](https://github.com/Greenstorm5417/void-packages-green):

    sudo xbps-install -S hp-mute-leds
    sudo ln -s /etc/sv/hp-mute-leds /var/service/

Or from source, which also starts the service (`./install.sh uninstall` reverts it):

    ./install.sh

Building needs a C compiler, make, pkg-config and libpulse headers
(`pulseaudio-devel`).

## Use

    hp-mute-leds status                 show whether each LED is lit
    hp-mute-leds on|off [speaker|mic]   set one LED, or both
    hp-mute-leds watch                  print mute changes, LEDs untouched
    hp-mute-leds daemon [-u USER]       follow the mute state

All but `watch` need root. The daemon follows whoever is logged in; to pick a user,
put `OPTS="-u alice"` in `/etc/sv/hp-mute-leds/conf`.

## How it works

The LEDs are set with raw HDA verbs through `/dev/snd/hwC*D*`: the speaker LED is
bits 2-3 of COEF `0x0b` on node `0x20`, the mic LED is GPIO 2 (active low). The root
process only does that. A child process running as the logged-in user talks to
PipeWire through its PulseAudio interface and sends back one byte per change.
