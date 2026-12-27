#!/usr/bin/env bash
set -euo pipefail

SDK=${ANDROID_HOME:-/usr/local/lib/android/sdk}
BT=$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)
PLAT=$(ls -d "$SDK"/platforms/android-* | sort -V | tail -1)
echo "BT=$BT PLAT=$PLAT"

rm -rf build out && mkdir -p build out

"$BT/aapt2" link -I "$PLAT/android.jar" --manifest src/AndroidManifest.xml -o out/base.apk
javac -source 1.8 -target 1.8 -bootclasspath "$PLAT/android.jar" -d build src/RecentsActivity.java
"$BT/d8" --lib "$PLAT/android.jar" --output out build/com/dsh/recents/*.class

cd out
cp base.apk unsigned.apk
zip -qj unsigned.apk classes.dex
keytool -genkeypair -keystore k.jks -alias k -keyalg RSA -keysize 2048 \
    -validity 10000 -storepass android -keypass android -dname "CN=dsh" 2>/dev/null
"$BT/apksigner" sign --ks k.jks --ks-pass pass:android --key-pass pass:android \
    --out recents.apk unsigned.apk
mkdir -p dsh-out && cp recents.apk dsh-out/
ls -l dsh-out
