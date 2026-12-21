# Templates, fonts, and images

## Design a template

A template is a piece of a screen that you design once, such as a row of a list.
It has a top element, usually a panel, and the elements that it holds.

1. Right-click in the Project Explorer, choose **Add New Template**, and type a
   name of one word, such as `Row`.
2. Design it on the canvas with the same tools as a screen. Keep exactly one top
   element. Names that you give to elements belong to the template, so two
   templates can each have an element called `title`.

To rename, duplicate, or delete a template, right-click it under **Templates**.
Undo brings a deleted template back. Studio saves templates in the project file.

### Add a copy of a template from a script

```c
Row *r = template("Row", list);
r.title.text = "Kitchen";
r.remove();
```

`template("Row", list)` adds a copy of the template `Row` as the last element of
`list`. Without `list`, the copy goes to the screen. A name after the copy, such
as `r.title`, is the element of that name in that copy. A template can have a
script of its own. It holds functions only, and `title` there means the part of
the copy where the event started. From your C code, add a copy with
`mui_rt_add()`.

**Test Events** shows the copies that a script adds. For the exported C code and
its limit of copies, see [Templates](08-exported-code.md#templates).

## Add fonts and images

A project keeps its fonts and images in the `assets` folder next to the
`.muiproj` file.

1. Choose **Project > Add Resource**.
2. Pick a font file or an image, give it a name, and choose the memory that
   holds it.
3. For a font, set the size, the bits per pixel, and the character ranges. For
   an image, choose the pixel type, and whether to compress it with run-length
   encoding.
4. Press F7 (**Project > Build Resources**).

Studio copies the file that you pick into `assets`. It doesn't write over a
file there: a different file with the same name gets a number.

You can also put files into `assets` yourself. The Project Explorer shows each
one that isn't a resource yet as **not set up**, and a build leaves it out and
warns you. Double-click it to set it up.

A `.png` file is an image and a `.ttf` or `.otf` file is a font. Any other file
is a **data** asset, which the build holds as it is. A script reads it by the
name of the resource, with `asset("name")` and the `asset_` functions, and the
editor completes the name and reports one that doesn't exist. **Test Board
Events** reads the file from your project.

Each data asset is followed by its CRC-32. In a bundle, data has its own
section, which you can put in a memory of its own.

In the C export, the memory of the resource decides where the asset goes:

- **Mapped** memory, which the CPU reads directly: a `const` array in
  `ui_assets.c`. To place it, define `UI_DATA_<NAME>_SECTION`.
- **External** memory: the bytes are in the memory's `.bin` file, which you
  program into it, and `ui_assets.h` has `UI_DATA_<NAME>_ADDR` and
  `UI_DATA_<NAME>_SIZE`. Scripts read it through `ui_port_read()`, as fonts and
  images are read.

**Build Resources** puts every data asset in the `.bin` file of its memory. In
`assets.h`, its size includes the 4 bytes of the CRC.

Compiled scripts are assets too. A bundle holds what every screen shares in one
entry and the code of each screen in its own, and the C export marks them with
`MUIS_CODE` and `MUIS_DATA`, which you can define to place them.

**Remove from Project** removes the resource, and keeps the file. A resource
whose file is gone shows **file missing**. A resource of an older project can
point to a file anywhere; it keeps working.

**Save Project As** copies the `assets` folder. Projects in the same folder
share it.

### Build output

Studio builds each resource into a `.bin` file for its memory and writes
`assets.h` with the addresses. The **Build Output** panel shows how full each
memory is. If a memory is too small, the panel says by how much.

To use a resource, type its name in the **Font** or **Image** property of an
element.
