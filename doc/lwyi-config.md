<!--
Copyright (c) 2025 Environmental Systems Research Institute, Inc.
SPDX-License-Identifier: Apache-2.0
-->

# lwyi-config

## Introduction

Running link-what-you-include against an old code base is likely to generate a
lot of errors at first. Fixing all these errors at once can be a significant
challenge and it may be reasonable to never fix all of the errors. In order to
allow some targets to not be "link-what-you-include clean", a configuration
file can be provided to limit what is expected of some targets, or to
completely exclude some target from verification.

An [example config file](lwyi-config.json) exists for this project.

## Format

There is a [schema file](doc/lwyi-config.schema.json) describing the expected
fields. The configuration file is a JSON document with an object as the root:

```json
{
  "pedantic": false,
  "follow_forwarding_targets": false,
  "targets": {
    "target_a": {
      "allow_includes": ["target_q", "target_r"],
      "allow_links": ["target_s"],
      "interface_include_prefixes": ["target_a_prefix"]
    },
    "target_b": {
      "allow_includes": true,
      "interface_allow_includes": true
    },
    "target_c": {
      "ignore": true
    }
  }
}
```

The root object recognizes the following fields:

### `pedantic`

An optional boolean that controls whether validation enforces strict coherence
of the include and link dependencies. If `false`, this currently means that a
target is permitted to link to a dependency with PUBLIC scope when only
INTERFACE scope is required. The default is `false`.

### `follow_forwarding_targets`

An optional boolean that controls how lwyi treats targets that exist only to
link other targets. The default is `false`.

For example, `mylib` below has no sources or headers of its own. It wraps
`mylib-impl`, which has the real ones:

```cmake
add_library(mylib INTERFACE)
target_link_libraries(mylib INTERFACE mylib-impl)

target_link_libraries(app PRIVATE mylib)
```

`app` links `mylib`, but the headers it includes belong to `mylib-impl`.

If `false`, including a header of `mylib-impl` in `app` is an error, because
`app` does not link `mylib-impl` directly.

If `true`, including a header of `mylib-impl` counts as including `mylib`. It
is only an error if `app` includes no header of `mylib-impl`, or includes them
with a different scope than it links `mylib` with.

This applies to every target that has no sources, no headers and no interface
include directories, and that links other targets with INTERFACE or PUBLIC
scope. Such a target may link several targets, in which case including a header
of any one of them is enough, and such targets can be chained. It does not
apply to ordinary libraries: if `mylib-impl` links `libz`, `app` must still
link `libz` to include its headers.

### `targets`

An optional object providing target specific [configuration
objects](#target-config), keyed by target name.

## Target Config

Each key-value pair in the `targets` object maps a target name to a JSON object
that may contain the following fields:

### `allow_includes`

An optional list of targets this target may include without linking, or a
boolean controlling whether all targets may be included without linking. The
default is `[]`, which is equivalent to `false`.

### `allow_links`

An optional list of targets this target may link without including, or a
boolean controlling whether all targets may be linked without including. The
default is `[]`, which is equivalent to `false`.

### `interface_allow_includes`

An optional boolean controlling whether other targets may include this target
without linking to it. Setting this to `true` is equivalent to adding this
target to the `allow_includes` list of all other targets. The default is
`false`.

### `interface_allow_links`

An optional boolean controlling whether other targets may link to this target
without including it. Setting this to `true` is equivalent to adding this
target to the `allow_links` list of all other targets. The default is `false`.

### `ignore`

An optional boolean that skips all validation of this target.

This is equivalent to setting `allow_includes`, `allow_links`,
`interface_allow_includes` and `interface_allow_links` to `true`, and cannot
be combined with any non-default value of those fields.

### `interface_include_prefixes`

An optional array of interface include prefixes for this target, which
disambiguates headers belonging to targets with overlapping interface include
directories. The default is `[]`.

