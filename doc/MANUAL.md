# Yeti manual

Yeti reads GNU makefiles, so for everything that's not mentioned here, the
[GNU make manual](https://www.gnu.org/software/make/manual/make.html) applies. This document only covers
what Yeti (or the original `kati`) adds to that, or does differently.

The executable is still called `ckati`, and the names of the additions still have `KATI` in them.

- [Running it](#running-it)
- [Command line options](#command-line-options)
- [Additions to the makefile language](#additions-to-the-makefile-language)
- [Differences from GNU make](#differences-from-gnu-make)

See also: [INTERNALS.md](../INTERNALS.md) about the design, and [TESTING.md](../TESTING.md) about the test suite.


## Running it

	ckati [options] [VAR=value ...] [target ...]

There are two modes:

- **Make mode** (the default): runs the recipes itself, like GNU make, but always one at a time.
- **Ninja mode** (`--ninja`): doesn't run any recipes, only writes these files, to be run by
  [Ninja](https://ninja-build.org/):

  | File | |
  |---|---|
  | `build.ninja` | The build rules |
  | `env.sh` | Sets the variables that the makefile exports (or unexports) |
  | `ninja.sh` | Loads `env.sh`, then runs `ninja` with its own arguments passed on |
  | `.kati_stamp` | What the result depends on, for `--regen` |

  Run `./ninja.sh` instead of plain `ninja` if the makefile exports anything, as `build.ninja` itself doesn't
  have those variables (only the target-specific ones).

In a makefile, `ifdef KATI` tells Yeti from GNU make.

Like in GNU make, a `VAR=value` on the command line wins over every assignment in the makefile, including the
target-specific ones and `+=`, except for those with `override`. **The original `kati` is different:** there,
the target-specific values win, and `+=` adds to the value from the command line.


## Command line options

Options that take a value accept both `--option=value` and `--option value`. The one-letter ones also accept
`-j8`, except `-f`, which only has the `-f FILE` form. Short options can't be combined (like `-sc`), and
unknown ones are errors.

Of `MAKEFLAGS` in the environment, only the variable assignments are used.

### General

| Option | |
|---|---|
| `-f FILE` | Read this makefile, instead of `GNUmakefile`, `makefile` or `Makefile`. Only one can be used; the last one wins. |
| `-C DIR` | Change to this directory first. |
| `-c` | Only check the makefile: read it and resolve the dependencies, but don't run or generate anything. |
| `-i` | Dry run: print the recipes, but don't run them. **In GNU make, this is `-n`, and `-i` means "ignore errors"!** Unlike there, lines with `@` are not printed. |
| `-s` | Don't print the recipes. |
| `-j N` | The depth of `local_pool` in Ninja mode (see `--remote_num_jobs`), and half of it is the `-j` of `$(MAKE)` there. Defaults to the number of CPUs. Has no effect on make mode. |
| `--gen_all_targets` | Build (or generate) every target that's not a prerequisite of another, not just the default one. |
| `--no_builtin_rules` | Drop the built-in rules (only `.c.o` and `.cc.o` exist). |
| `--use_find_emulator` | Run the common forms of `$(shell find ...)` internally, which is faster, and also makes `--regen` faster. |
| `--ignore_optional_include=PATTERN` | Skip the matching files in `-include`. `PATTERN` can have a `%`, like in `$(filter)`. |

### Ninja mode

| Option | |
|---|---|
| `--ninja` | Generate Ninja files, instead of running the recipes. |
| `--ninja_dir=DIR` | Put the generated files here. It must exist. |
| `--ninja_suffix=SUFFIX` | Add this to the names of the generated files, e.g. `build-x.ninja` for `-x`. |
| `--remote_num_jobs=N` | Run Ninja with `-jN` in `ninja.sh`, but limit the recipes that have no other pool to `-j` jobs (by putting them in `local_pool`). |
| `--default_pool=POOL` | The Ninja pool for the recipes that don't set `.KATI_NINJA_POOL`. |
| `--detect_depfiles` | Find the dependency files by looking for `-MD`/`-MMD` in the compile commands. (Or set `.KATI_DEPFILE` instead.) |
| `--detect_android_echo` | Use the first `@echo ...` of a recipe as its description in Ninja, instead of running it. Also leaves out the target called `out`. |
| `--use_ninja_validations` | Allow `.KATI_VALIDATIONS`. Needs Ninja 1.11+. |
| `--no_ninja_prelude` | Leave out the common definitions (`builddir`, `local_pool`, `_kati_always_build_`) from the beginning of the file, e.g. to include it in another one that has them. |
| `--empty_ninja_file` | Write no rules in `build.ninja`. |
| `--use_ninja_phony_output` | Mark phony targets with `phony_output = true`. Only for Android's version of Ninja. |
| `--emit_sandbox_disabled` | Mark recipes with `sandbox_disabled = true`, unless listed in `.KATI_SANDBOXED`. Not for the standard Ninja, either. |

### Regenerating the Ninja files

| Option | |
|---|---|
| `--regen` | Only generate the files again if something they depend on has changed. |
| `--regen_ignoring_kati_binary` | Don't regenerate just because `ckati` itself is newer. |
| `--ignore_dirty=PATTERN` | Don't regenerate because of the matching files, `$(wildcard)` patterns, or `$(shell)` commands with a matching word. |
| `--no_ignore_dirty=PATTERN` | Exceptions from `--ignore_dirty`. |
| `--regen_debug` | Print details about the check. |
| `--dump_kati_stamp` | Only do the check, and print the state of each dependency. |

`--regen` looks for changes in:

- the makefiles, and the files named in `$(KATI_extra_file_deps)`
- the results of `$(wildcard)`, `$(shell)` and `$(file <...)`; this means running the `$(shell)` commands again
- `PATH`, and the environment variables used by the makefile
- the command line, which must be exactly the same, including `--regen` and its related options
- `ckati` itself

### Warnings and errors

Each `--warn_...` option has a `--werror_...` pair, which makes it an error.

| Option | |
|---|---|
| `--warn` | Warn about suspicious expressions: unknown functions, unmatched parentheses, variable names with spaces or parentheses, `$(eval)` in recipes. Also about ambiguous implicit rules, when only their order decides which one makes a target, e.g. `%.o: %.c` and `%.o: %.cpp`, if both `x.c` and `x.cpp` exist. |
| `--color_warnings` | Print warnings and errors in color. |
| `--warn_implicit_rules` | Pattern rules are used. |
| `--warn_suffix_rules` | Suffix rules are used. Also add `--no_builtin_rules`, or it will complain about the built-in ones, too. |
| `--warn_real_to_phony` | A real target depends on a phony one (so it's always rebuilt). |
| `--top_level_phony` | For the above, also take prerequisites as phony if they have no rule, nor a `/` in their names. |
| `--warn_phony_looks_real` | A phony target has a `/` in its name. |
| `--warn_real_no_cmds` | A real target has prerequisites, but no recipe. (\*) |
| `--warn_real_no_cmds_or_deps` | A real target has neither prerequisites nor a recipe. (\*) |
| `--writable=PREFIX` | Warn about targets whose path doesn't start with this. Can be repeated. |
| `--werror_writable` | Make that an error. |
| `--werror_overriding_commands` | Make it an error if a target has more than one recipe. (Otherwise it's just a warning, like in GNU make.) |
| `--werror_find_emulator` | Make the warnings of `--use_find_emulator` errors. |

(\*) Only works together with both `--werror_writable` and `--werror_phony_looks_real`.

### Debugging

| Option | |
|---|---|
| `-d` | Add the makefile location of each rule to `build.ninja`, as comments. |
| `--kati_stats` | Print timing and other statistics. |
| `--dump_include_graph=FILE` | Write which makefile includes which others, as JSON. `-` is the standard output. |
| `--dump_variable_assignment_trace=FILE` | Write where each variable is set and used, as JSON. `-` is the standard error. |
| `--variable_assignment_trace_filter=PATTERNS` | Limit that to the matching variables (a space-separated list). |

### Separate tools

These only work as the first argument, and ignore everything else above:

| Command | |
|---|---|
| `ckati --realpath FILE...` | Print the absolute paths of the files that exist, with symlinks resolved. |
| `ckati --dump_stamp_tool [--files] [--env] [--globs] [--cmds] [--finds] STAMP` | Print the contents of a `.kati_stamp` file. The default is `--files`. |


## Additions to the makefile language

GNU make ignores all of these: to it, the special names are just ordinary variables and targets, and the
functions expand to nothing. (The exception is `$=`.)

### Target-specific variables

These describe how to build a target. Unlike ordinary target-specific variables, they only apply to the target
itself, not to its prerequisites.

```make
parser.c: .KATI_IMPLICIT_OUTPUTS := parser.h
parser.c: parser.y
	bison -d -o parser.c parser.y

main.o: .KATI_DEPFILE := main.d
main.o: main.c
	$(CC) -MMD -MF main.d -c -o $@ $<
```

Like in the recipe, the values can use the automatic variables and the other variables of the target. But as
`.KATI_IMPLICIT_OUTPUTS` and `.KATI_VALIDATIONS` change what depends on what, the ones inherited from another
target don't work there: those are not known yet.

| Variable | |
|---|---|
| `.KATI_IMPLICIT_OUTPUTS` | Other files made by the same recipe. They can't have recipes of their own. Works in both modes. |
| `.KATI_DEPFILE` | The dependency file written by the compiler, for Ninja to read. |
| `.KATI_NINJA_POOL` | The Ninja pool to run the recipe in. `none` means no pool, not even the default one. The pool must be defined elsewhere, except for Ninja's own `console`. |
| `.KATI_VALIDATIONS` | Targets to also build whenever this one is built, but without waiting for them, e.g. a linter. Needs `--use_ninja_validations`. Make mode doesn't build them. |
| `.KATI_TAGS` | Written as `tags = ...` to the Ninja file. Only for Android's version of Ninja. |

### Special targets

Both only matter in Ninja mode.

| Target | |
|---|---|
| `.KATI_RESTAT: target...` | If the recipe leaves the target unchanged, don't rebuild what depends on it (`restat = 1`). |
| `.KATI_SANDBOXED: target...` | Exceptions from `--emit_sandbox_disabled`. |

### Special variables

| Variable | |
|---|---|
| `KATI` | `ckati`, unless set otherwise. |
| `.KATI_READONLY` | Assign the names of variables to this to make any later change to them an error. |
| `.KATI_ALLOW_RULES` | Set to `warning` or `error` to get that for each rule from there on. Anything else allows them again. |
| `.KATI_SYMBOLS` | Like `.VARIABLES`, but without those that look like functions (e.g. because of using `$(1)`), so the rest are safer to expand. |

### Final assignment: `$=`

`$=` right after any assignment operator also makes the variable read-only:

```make
VERSION :=$= 1.0
VERSION := 2.0    # Error: cannot assign to readonly variable
```

It's the same as adding `.KATI_READONLY := VERSION`, but GNU make doesn't understand it.

### Functions

Regenerating the Ninja files:

| Function | |
|---|---|
| `$(KATI_shell_no_rerun cmd)` | Like `$(shell)`, but `--regen` ignores it. Not allowed in recipes in Ninja mode. |
| `$(KATI_file_no_rerun op,text)` | The same for `$(file)`. |
| `$(KATI_extra_file_deps files)` | Regenerate if these change. They must exist. |

Restricting the use of variables:

| Function | |
|---|---|
| `$(KATI_deprecated_var names[,message])` | Warn when these are used or set. |
| `$(KATI_obsolete_var names[,message])` | The same, but as an error. |
| `$(KATI_deprecate_export message)` | Warn about each later `export` and `unexport`. |
| `$(KATI_obsolete_export message)` | The same, but as an error. |
| `$(KATI_visibility_prefix name,paths)` | Only allow using the variable in these makefiles, or in those under these directories. |

Others:

| Function | |
|---|---|
| `$(KATI_foreach_sep var,separator,list,text)` | Like `$(foreach)`, but with this between the results, instead of a space. |
| `$(KATI_variable_location names)` | Where each was last set, as `file:line`. |
| `$(KATI_profile_makefile files)` | Always include these makefiles in the details of `--kati_stats`. |


## Differences from GNU make

This is about the differences that are deliberate, or come from the design. Features that are simply missing
yet are tracked as issues, labeled
[GNU make compat.](https://github.com/x1ab/yeti/issues?q=is%3Aissue+is%3Aopen+label%3A%22GNU+make+compat.%22)

- **Version:** `MAKE_VERSION` is `4.2.1`, the version Yeti is tested against.
- **Options:** most of GNU make's are not supported, and [`-i`](#general) means something else.
- **Implicit rules** only use a prerequisite if it exists, or can be made. In GNU make, it's also enough if the
  makefile just mentions it somewhere, even as the prerequisite of an unrelated target. (See
  [#31](https://github.com/x1ab/yeti/issues/31) for what this changes.)
- **Included makefiles** are not (re)built; they must already exist (except with `-include`).
- **Unsupported special targets**, like `.ONESHELL` or `.SECONDEXPANSION`, are ignored with a warning.
  `.SHELLFLAGS` is also ignored, but silently.
- **`V != command`** removes every newline from the end of the output, like `$(shell)`. GNU make only removes the
  last one, and changes the others to spaces.
- **Literal spaces in variable names** are always an error. GNU make takes
  `target: a b = x` as a list of prerequisites.
- **`.WAIT`** is ignored with a warning in make mode, and is an error in Ninja mode.
- **Syntax errors in recipes**, like `$(x`, give a warning when the makefile is read. Like in GNU make, they are
  only errors if the recipe has to run.

In Ninja mode:

- **`$(shell)` in a recipe** is not run by Yeti, but becomes a `$(...)` of the shell in the generated command.
  So, its result can't be passed to other functions, as in `$(if $(shell ...),...)`: that's an error.
- **`$(file)`** and **`$(eval V != ...)`** in a recipe are errors.
- **`$(info)`, `$(warning)` and `$(error)` in a recipe** only print when Ninja runs it.
- **Syntax errors in recipes** are also only errors when Ninja runs it.
- **`$(MAKE)`** is `make -jN`, i.e. recursive makefiles are run by GNU make, not Yeti. Set `MAKE` to change that.
