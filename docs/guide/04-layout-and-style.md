# Layout and style

## Lay out elements

By default, you place an element with a position and a size. For a layout that
adapts, use a layout element from the **Layout** group of the toolbox:

- A **Row** places its children from left to right.
- A **Column** places its children from top to bottom.
- A **Grid** places its children in cells that you define with `rows` and
  `cols`.

Inside a row or a column, a child has no **Left** and **Top**. Studio shows
**Grow**, **Margin**, and **Align self** instead. Inside a grid, a child has **Row**,
**Col**, **Row span**, **Col span**, and **Cell**.

For the rules that the runtime follows, see [Lay out a document](https://github.com/TannerHollis/mUI/blob/HEAD/docs/RUNTIME_TAGS.md#lay-out-a-document).

To reorder the children of a row or a column, drag a child along the row. A line
shows where it lands. To add an element at a specific place, drop it where you
want it. Resizing a child changes only its width and height.

## Style elements with rules

A style rule sets the look of every element that has a tag or a class. Rules
live in the `<style>` element of a screen.

1. Choose **View > Styles**, and then click **Add style rules**.
2. Write rules, one per block:

   ```text
   button { bg: #3e7cb1; color: #f5f7fa; radius: 6 }
   .dim { color: #7b8794 }
   ```

3. Select an element, and type a class name in its **Class** property. Studio
   suggests the classes that your rules define.

For the rules that the runtime accepts, see [Style a document](https://github.com/TannerHollis/mUI/blob/HEAD/docs/RUNTIME.md#style-a-document).

A rule can set `bg`, `color`, `radius`, `border`, `border-color`, and `shadow`.
An attribute on the element itself wins over a rule. The panel names the rules
that the runtime would skip, such as a selector that isn't a tag or a class, and
a property that a rule can't set. The canvas applies your rules as you type.

## Choose the style of your screens

Choose **Project > Project Properties**, open the **Display** tab, and set
**Screen style** to **Dark**, **Light**, **Black and white**, **mUI Light**, or
**mUI Dark**. The canvas draws with it, and the C export sets it in `ui_init()`.
A program that loads a bundle sets the style itself, with the matching
`mui_style_...()` function.
