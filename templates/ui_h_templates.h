/* SPDX-License-Identifier: Apache-2.0 */
/* Adds a copy of a template as the last child of `parent`, or of the current screen
 * when `parent` is NULL, and returns it. It returns NULL when UI_COPIES copies are
 * on the screen already, or memory runs out. ui_part() returns the element of that name in a copy, and ui_copy_of() the copy
 * that an element is in. */
mui_obj_t *ui_add(mui_obj_t *parent, const char *name);
mui_obj_t *ui_part(mui_obj_t *copy, const char *name);
mui_obj_t *ui_copy_of(mui_obj_t *o);

