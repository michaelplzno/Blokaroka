# Blokaroka 1.3.2 for Microsoft Store

## What's new

The Taskbar Express has a station bell! When a new creation joins the community train, the signal waves twice, chimes and stays gold. Click it to call the train and grab a build. The visible signal checks for arrivals about once a minute. Turn off New car alerts under Taskbar Express to stop background checks.

## Release checks

1. Build the x86 package with version 1.3.2.0. Compare the manifest to 1.3.1.0 and verify that only the version changed. Check that the executable matches the tested build.
2. Run the [Windows tests](../COMPILING.md). With the offline override, run `train_visit_test.exe --offline`. With the public train, run `train_visit_test.exe --live` to simulate an arrival with temporary local history. Neither check posts a shipment.
3. Keep the existing screenshots, trailer, ratings, prices and sharing disclosures. Update What's new and replace the x86 package.
4. After publication, verify the [Store](https://apps.microsoft.com/detail/9n1chd6cdjdc) offers the signed update. Check the first quiet visit, arrival bell, gold signal, pickup and saved alert preference.
