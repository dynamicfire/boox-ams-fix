#!/system/bin/sh
# Runs before Magisk mounts module files. Keeps the patched jar in step with the firmware:
# when a system update changes the stock services.jar, patch the new one before it is mounted.
# If that fails, mount an unmodified copy instead, so the system boots as stock.
MODDIR=${0%/*}
umask 022
JAR=/system/framework/services.jar
OUT=$MODDIR/system/framework/services.jar
LOG=$MODDIR/patch.log
DESC="Fixes the Magisk app stuck at its splash screen on Boox firmware 4.1+. Patches 1 byte in this device's own services.jar and re-patches automatically after a firmware update."

cur=$(sha1sum "$JAR" | cut -d' ' -f1)
if [ "$cur" != "$(cat "$MODDIR/stock.sha1" 2>/dev/null)" ] || [ ! -s "$OUT" ]; then
    echo "services.jar changed (now $cur, $(getprop ro.build.display.id)); patching again" > "$LOG"
    case $(getprop ro.product.cpu.abi) in
        arm64*) ABI=arm64-v8a ;;
        *)      ABI=armeabi-v7a ;;
    esac
    mkdir -p "$MODDIR/system/framework"
    "$MODDIR/bin/$ABI/amspatch" "$JAR" "$OUT.new" >> "$LOG" 2>&1
    rc=$?
    if [ $rc -eq 0 ]; then
        mv -f "$OUT.new" "$OUT"
        rm -f "$MODDIR/skip_mount"
        status="[OK: patched again after a system update]"
    else
        rm -f "$OUT.new"
        cp -f "$JAR" "$OUT"
        touch "$MODDIR/skip_mount"
        status="[NOT ACTIVE: patch failed on this firmware (code $rc), see patch.log]"
    fi
    chmod 0644 "$OUT"
    chcon u:object_r:system_file:s0 "$OUT"
    echo "$cur" > "$MODDIR/stock.sha1"
    echo "$status" >> "$LOG"
    sed -i "s|^description=.*|description=$status $DESC|" "$MODDIR/module.prop"
fi

# Drop any stale compiled code for services.jar
rm -f /data/dalvik-cache/arm64/system@framework@services.jar@classes.* /data/dalvik-cache/arm/system@framework@services.jar@classes.* 2>/dev/null
