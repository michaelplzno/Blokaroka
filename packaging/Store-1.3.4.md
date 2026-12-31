# Blokaroka 1.3.4 for Microsoft Store

## What's new

Blokaroka pauses while your screen is off and gives your monitors time to reconnect when your PC wakes up. If two builds stay stuck inside each other for two seconds, watch them wiggle and spring apart with a flash of sparks. Connected bloks stay together.

## Release checks

1. Compare the x86 package manifest with 1.3.3.0. Only the version should change to 1.3.4.0. Check the packaged executable against the tested build.
2. Run the [Windows tests](../COMPILING.md), including the private desktop tests, and check the public train with `train_visit_test.exe --live` without submitting a car.
3. Replace the x86 package and update What's new. Keep the existing media, ratings, pricing and sharing disclosures.
4. Check the [Store download](https://apps.microsoft.com/detail/9n1chd6cdjdc) after publication. On a disposable layout, try waking a multi-monitor desktop and separating two overlapping constructions.
