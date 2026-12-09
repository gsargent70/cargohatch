#!/bin/sh
# NAV-22: "Show in folder" starts CargoHatch when it's closed. On a private
# session bus, with a scratch home: a normal start, while CargoHatch opens
# folders for other programs, writes the D-Bus service file; once it has
# ended, a ShowItems call makes D-Bus start it again with --service, which
# answers the call. Skipped without dbus-run-session or gdbus.
#
#   tests/activation.sh build/cargohatch
set -eu
APP="$(realpath "$1")"
for tool in dbus-run-session gdbus; do
    if ! command -v "$tool" >/dev/null; then
        echo "SKIP activation: no $tool"
        exit 0
    fi
done

DIR="$(mktemp -d)"
# Anything still running from the scratch home is stopped at the end.
sweep() {
    for p in /proc/[0-9]*; do
        if { tr '\0' '\n' <"$p/environ"; } 2>/dev/null | grep -qx "HOME=$DIR/home"; then
            kill "${p#/proc/}" 2>/dev/null || true
        fi
    done
    rm -rf "${DIR:?}"
}
trap sweep EXIT
mkdir -p "$DIR/bin" "$DIR/home" "$DIR/config" "$DIR/data/applications" "$DIR/cache" "$DIR/state" "$DIR/folder"
printf 'a' >"$DIR/folder/a.txt"
# Drives and shares are looked for with gio, which would start gvfs on the
# private bus beside the real one; a gio that knows of none keeps it out.
printf '#!/bin/sh\nexit 0\n' >"$DIR/bin/gio"
chmod +x "$DIR/bin/gio"
PATH="$DIR/bin:$PATH"
printf '[Default Applications]\ninode/directory=cargohatch.desktop\n' >"$DIR/config/mimeapps.list"
# Where the package would put it, so the default names a real entry.
printf '[Desktop Entry]\nType=Application\nName=CargoHatch\nExec=cargohatch %%U\nMimeType=inode/directory;\n' \
    >"$DIR/data/applications/cargohatch.desktop"
# The other file manager chosen later: it must exist, or a default naming
# nothing falls back to the first that opens folders, which on a system
# with no other file manager (a CI container) is CargoHatch again.
printf '[Desktop Entry]\nType=Application\nName=Other\nExec=other %%U\nMimeType=inode/directory;\n' \
    >"$DIR/data/applications/other.desktop"
# Only the test's own entries, not the system's.
export XDG_DATA_DIRS="$DIR/none"

# A bus that starts services from the scratch folders only, so no file
# manager on the system answers in CargoHatch's place. Another file
# manager's service file stands in a later folder, as one in /usr/share
# does; the user's own folder isn't there yet, as on a first install, so
# the bus only finds CargoHatch's file once CargoHatch has it look again.
mkdir -p "$DIR/system/services"
printf '#!/bin/sh\ntouch "%s/rival-started"\n' "$DIR" >"$DIR/bin/rival"
chmod +x "$DIR/bin/rival"
printf '[D-BUS Service]\nName=org.freedesktop.FileManager1\nExec=%s/bin/rival\n' "$DIR" \
    >"$DIR/system/services/org.freedesktop.FileManager1.service"
cat >"$DIR/bus.conf" <<EOF
<busconfig>
  <type>session</type>
  <listen>unix:tmpdir=$DIR</listen>
  <servicedir>$DIR/data/dbus-1/services</servicedir>
  <servicedir>$DIR/system/services</servicedir>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
EOF

export HOME="$DIR/home" XDG_CONFIG_HOME="$DIR/config" XDG_DATA_HOME="$DIR/data" \
    XDG_CACHE_HOME="$DIR/cache" XDG_STATE_HOME="$DIR/state" QT_QPA_PLATFORM=offscreen APP DIR PATH
unset CARGOHATCH_CONTROL CARGOHATCH_CONFIG

dbus-run-session --config-file="$DIR/bus.conf" -- sh -eu -c '
SERVICE="$XDG_DATA_HOME/dbus-1/services/org.freedesktop.FileManager1.service"
fail() { echo "FAIL activation: $*" >&2; exit 1; }
pid_of() {
    gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus \
        --method org.freedesktop.DBus.GetConnectionUnixProcessID "$1" 2>/dev/null | sed -n "s/^(uint32 \\([0-9]*\\),)$/\\1/p"
}
# Stops the CargoHatch on this bus, if any, and waits until it has gone.
stop() {
    pid="$(pid_of io.github.gsargent70.CargoHatch)"
    [ -n "$pid" ] || return 0
    kill "$pid"
    i=0
    # Ended once gone, or a zombie (state Z) its parent, this shell, has
    # yet to collect.
    while kill -0 "$pid" 2>/dev/null && [ "$(cut -d" " -f3 /proc/$pid/stat 2>/dev/null)" != Z ]; do
        i=$((i + 1)); [ $i -lt 100 ] || fail "CargoHatch $pid did not end"
        sleep 0.1
    done
}
trap stop EXIT
wait_owner() {
    i=0
    until [ -n "$(pid_of io.github.gsargent70.CargoHatch)" ]; do
        i=$((i + 1)); [ $i -lt 100 ] || fail "CargoHatch did not take its bus name"
        sleep 0.1
    done
}

# A normal start writes the file, naming this program.
"$APP" "$DIR/folder" >"$DIR/first.log" 2>&1 &
i=0
until [ -f "$SERVICE" ]; do
    i=$((i + 1)); [ $i -lt 100 ] || fail "no service file after a normal start"
    sleep 0.1
done
grep -qx "Exec=$APP --service" "$SERVICE" || fail "service file: $(cat "$SERVICE")"
wait_owner
stop

# Closed now: the call starts it, and it answers.
gdbus call --session --timeout 20 --dest org.freedesktop.FileManager1 --object-path /org/freedesktop/FileManager1 \
    --method org.freedesktop.FileManager1.ShowItems "[\"file://$DIR/folder/a.txt\"]" "" >/dev/null ||
    fail "ShowItems was not answered$([ -f "$DIR/rival-started" ] && echo ": the other file manager was started")"
pid="$(pid_of org.freedesktop.FileManager1)"
[ -n "$pid" ] || fail "nothing holds org.freedesktop.FileManager1"
tr "\0" " " </proc/$pid/cmdline | grep -q -- "--service" || fail "not started by D-Bus: $(tr "\0" " " </proc/$pid/cmdline)"
[ "$(pid_of io.github.gsargent70.CargoHatch)" = "$pid" ] || fail "the started copy is not the one CargoHatch"

# A second --service while it runs ends at once.
if "$APP" --service >/dev/null 2>&1; then fail "a second --service did not refuse"; fi
stop

# No longer the default: the next start takes the file away.
printf "[Default Applications]\ninode/directory=other.desktop\n" >"$XDG_CONFIG_HOME/mimeapps.list"
"$APP" "$DIR/folder" >"$DIR/second.log" 2>&1 &
i=0
while [ -f "$SERVICE" ]; do
    i=$((i + 1)); [ $i -lt 100 ] || fail "the service file stayed after the default moved"
    sleep 0.1
done
wait_owner
stop
echo "PASS activation"
'
