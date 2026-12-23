# Blokaroka 1.3.1 for Microsoft Store

## What's new

Blokaroka 1.3.1 makes dragging bloks smoother on large desktops and across multiple monitors. The game redraws only the areas that change, does less work when everything is still, and keeps falling bloks moving more consistently at different frame rates.

## Release checks

1. Build the x86 Store package with version 1.3.1.0. Compare the identity, publisher, executable and capabilities against the 1.3.0.0 package. Only the version and executable content should change.
2. Run the [Windows tests](../COMPILING.md) and read the public train with `train_visit_test.exe --live`. Test submissions on staging.
3. Check dragging across monitor seams, transparent click-through, gravity and the idle desktop. See the [performance results](../RENDERING.md).
4. Keep the existing [listing](Store-1.3.0.md), screenshots, trailer, ratings and sharing disclosures. Update What's new and replace the x86 package.
5. After publication, verify the [Microsoft Store](https://apps.microsoft.com/detail/9n1chd6cdjdc) offers the signed update over 1.3.0.0. Check saved layouts and private ticket recovery.
