# Design: the target profile of a project

Status: steps 1 to 4 are built (data and file, build and report and C export, Toolbox and Inspector and style rules, and the Target tab of Project Properties). The script rules per feature, other than float, wait for the runtime's `without` masks. The presets are Studio's own lists for now, until the runtime has a size matrix.

A project can say what its board supports, and Studio then keeps the designer
inside it. The profile is a contract for the designer. It is not a registration
list: Studio never writes the firmware's list of tags, and the firmware stays
the place that decides what it links.

## Data model

One profile per project, stored in the `.muiproj` as `<target>`:

```xml
<target preset="standard" float="false">
  <off tag="chart"/> <off tag="arc"/>
  <off switch="MUI_CFG_SHADOW"/> <off switch="MUI_SC_STRINGS"/>
  <limit name="screens" value="8"/> <limit name="flash" value="262144"/>
</target>
```

- **Everything is allowed by default.** A project without `<target>` is "Full",
  so old projects open as before. The profile stores only what is turned off and
  the limits that are set. `preset` is a label for the menu and has no effect.
- **Tags** are the rows of `mui_rt_target_tags()`: the widgets a screen can use.
  A tag that has `requires` is off when its requirement is off.
- **Switches** are the rows of `mui_rt_target_switches()`: the engine features
  (`MUI_CFG_*`), the runtime features (`MUI_RT_*`), and the script features
  (`MUI_SC_*`). `requires` links them, so turning one off turns off what needs
  it, and the checklist shows that.
- **Limits** are numbers: screens, elements per screen, timers, navigation depth,
  template copies, the script memory block, and flash and RAM budgets. They come
  from a table that the runtime keeps next to the other two. The existing
  `float="false"` becomes the same thing as `MUI_SC_FLOAT` off.
- `core/TargetProfile.{h,cpp}` holds it: `allows(tag)`, `allows(switch)`,
  `limit(name)`, `violations(project)`, and `estimate(project)` for the flash and
  RAM total. It reads the tables with `mui_rt_target_*()`, so there is one source
  of truth in `rt/`.

## What the designer sees

1. **New Project** gets a step, "What does your board support?". It offers the
   presets **Minimal**, **Standard**, **Full**, and **Match my firmware**. The
   last reads a report or header of the firmware (the output of
   `mui_rt_have_mask()` and the registered tags) or the needs that a build report
   already recorded.
2. Below the presets, a checklist tree: widgets, display features, runtime
   features, script features, limits. Each item has a plain-language name and its
   flash cost from the table. A bar shows the total estimate against the flash
   budget. Turning an item off turns off what needs it, and says so.
3. **Project > Target** opens the same page later.

## What is enforced, and where

| Where | What happens for something that is off |
|---|---|
| Toolbox | The widget is hidden, or disabled with a tooltip that says why. |
| Inspector | Attributes of an off feature (for example `shadow`, `opacity`) are not listed. |
| Script editor | A use of an off script feature is an error, through the compiler's `without` mask and `no_float`. |
| Style rules | A declaration of an off feature is a problem in the style check. |
| Build bundle, Export C code | A screen that uses an off widget or feature, or goes over a limit, is a build error with the screen, element and line. |
| Build report | Lists needs against the profile, and the build fails if a need is outside it. |
| C export | Emits only the allowed widgets and writes the matching `MUI_*` switches into the generated config header. |
| Opening a project | If the content breaks the profile, Studio lists the violations. It deletes nothing. |

The build report also writes the profile, so the firmware side can compare it
with `mui_rt_target_*()`.

## What it does not do

- It does not write the firmware's registration list. The report and the header
  are for the implementer to read.
- It does not change a screen. A violation is reported until the designer fixes it.

## Steps

1. `core/TargetProfile` and the `.muiproj` format, with tests.
2. Enforcement in the build, the report, and the C export.
3. Enforcement in the Toolbox, Inspector, script editor, and style check.
4. The New Project step and the Project > Target page.
5. Guide, EXPORT.md, and screenshots.

## Needs from the runtime

- The limits table: names, defaults, and which one a tool can check
  (`MUI_RT_ITEMS_MAX`, `MUI_CFG_TABS_MAX`, the VM sizes).
- The `without` mask of the script compiler for each `MUI_SC_*` switch, and the
  error text, so that the script editor can say what is off.
- The size matrix per preset, so that the presets are real numbers.
