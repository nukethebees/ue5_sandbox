# Compare structured values

Use `ioj::DiffReport` from `<ioj/structural_diff.h>` for field paths and mismatched values. Floats compare exactly. Pointers compare by identity.

For an aggregate, define a static constexpr `member_names` array of C++ field names in declaration order to compare each field recursively. Generated records with structural comparison enabled supply this array. A custom `diff_members` overload takes precedence.

In a GoogleTest target linked to `native-test-support`, include `<ioj/testing/structural_diff.h>`:

```cpp
EXPECT_PRED_FORMAT2(ioj::testing::structurally_equal, expected, actual);
```
