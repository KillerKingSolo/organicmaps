#!/bin/bash
# Runs the screenshot test on a started emulator and copies the images.
set -euxo pipefail
cd android
./gradlew -Parm64 installFdroidDebug installFdroidDebugAndroidTest
RUNNER=$(adb shell pm list instrumentation | tr -d '\r' | sed -n 's/^instrumentation:\(app.organicmaps[^ ]*\/androidx.test.runner.AndroidJUnitRunner\).*/\1/p' | head -1)
PACKAGE=$(adb shell pm list packages app.organicmaps | tr -d '\r' | sed 's/^package://' | grep -v '\.test$' | head -1)
adb shell am instrument -w -e class app.organicmaps.routing.LanesScreenshotTest "$RUNNER" | tee ../test.log
adb logcat -d -t 2000 > ../logcat.txt
adb exec-out run-as "$PACKAGE" tar -c -C files screenshots | tar -x -C .. || true
ls -l ../screenshots
grep -q '^OK (' ../test.log
