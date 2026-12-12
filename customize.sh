# Magisk module installer hook (sourced by Magisk's installer).
# Patches this device's own /system/framework/services.jar instead of shipping one,
# so the module works on any Boox device and firmware that has the bug.

JAR=/system/framework/services.jar
BB=/data/adb/magisk/busybox

ui_print "=========================================="
ui_print "  Boox AMS NullPointerException Fix v2.0"
ui_print "=========================================="
ui_print "  Model:    $(getprop ro.product.model)"
ui_print "  Firmware: $(getprop ro.build.display.id)"

case "$ARCH" in
    arm64) ABI=arm64-v8a ;;
    arm)   ABI=armeabi-v7a ;;
    *)     abort "! Unsupported architecture: $ARCH" ;;
esac
set_perm_recursive "$MODPATH/bin" 0 0 0755 0755
PATCHER=$MODPATH/bin/$ABI/amspatch

# Read the stock jar. If a module (for example an older version of this one) already
# mounts its own services.jar over it, read the original from a private mount namespace
# with that mount removed. The running system is not affected.
STOCK=$TMPDIR/services.stock.jar
if grep -q " $JAR " /proc/self/mountinfo; then
    ui_print "- services.jar is replaced by a module; reading the original"
    $BB unshare -m --propagation private sh -c \
        "while grep -q ' $JAR ' /proc/self/mountinfo; do umount -l $JAR || exit 1; done; cp $JAR $STOCK" \
        || abort "! Could not read the original services.jar"
else
    cp "$JAR" "$STOCK" || abort "! Could not read $JAR"
fi

ui_print "- Patching services.jar"
mkdir -p "$MODPATH/system/framework"
OUT=$MODPATH/system/framework/services.jar
"$PATCHER" "$STOCK" "$OUT" > "$TMPDIR/patch.log" 2>&1
rc=$?
while IFS= read -r line; do ui_print "  $line"; done < "$TMPDIR/patch.log"
case $rc in
    0) ;;
    2) abort "! The original services.jar is already patched. Remove any other module that replaces services.jar, reboot, then install again." ;;
    3) abort "! This firmware does not have the Boox code that crashes: the fix is not needed. Nothing was installed." ;;
    *) abort "! Patch site not found on this firmware. Nothing was installed. Please open an issue with your model and firmware." ;;
esac

sha1sum "$STOCK" | cut -d' ' -f1 > "$MODPATH/stock.sha1"
cp "$TMPDIR/patch.log" "$MODPATH/patch.log"
set_perm_recursive "$MODPATH/system" 0 0 0755 0644 u:object_r:system_file:s0
set_perm "$MODPATH/stock.sha1" 0 0 0644
set_perm "$MODPATH/patch.log" 0 0 0644
rm -f "$STOCK"

# Drop any stale compiled code for services.jar
rm -f /data/dalvik-cache/arm64/system@framework@services.jar@classes.* /data/dalvik-cache/arm/system@framework@services.jar@classes.* 2>/dev/null

ui_print "- Done. Reboot to apply."
ui_print "=========================================="
