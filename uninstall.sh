#!/system/bin/sh
# Drop any compiled code made from the patched services.jar
rm -f /data/dalvik-cache/arm64/system@framework@services.jar@classes.* /data/dalvik-cache/arm/system@framework@services.jar@classes.* 2>/dev/null
