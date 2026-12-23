# Blokaroka 1.3.3 for Microsoft Store

## What's new

Snap two builds together and keep dragging. You can add another blok without letting go. When a tower is in the way of a train pickup, the creation floats under your pointer until it has room. Let go while it's still translucent to put it back on the passing car. Fresh layouts also start with more space between bloks.

## Release checks

1. Build the x86 package from the release source and pinned Box2D revision. Compare its manifest with 1.3.2.0. Only the version should change to 1.3.3.0. Verify that the packaged executable matches the tested build.
2. Run the [Windows tests](../COMPILING.md), including the offline practice ride. Run `train_visit_test.exe --live` with the public train for a read-only check.
3. Replace the x86 package and update What's new. Keep the existing media, ratings, pricing and sharing disclosures.
4. After publication, check the [Store download](https://apps.microsoft.com/detail/9n1chd6cdjdc). Try a chained snap, a blocked pickup across two displays and repeated resets on a disposable layout.
