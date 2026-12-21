/* SPDX-License-Identifier: Apache-2.0 */
/* ---- the scripts */

static void ui_script_call(const char *name, const char *id)
{
    if (!id[0] && g_target) id = "~self";       /* an element with no id can still be `self` */
    const int32_t self = id[0] ? muis_element(id) : -1;
    if (muis_call(name, "ve", &self) || muis_fault != MUIS_OK) return;
    muis_call(name, "v", NULL);
}

static mui_obj_t *ui_element(const char *id)
{
    const ui_element_t *e = g_current ? g_current->elements : NULL;
    if (!strcmp(id, "~self")) return g_target && mui_obj_valid(g_target) ? g_target : NULL;
    for (; e && e->id; e++)
        if (!strcmp(e->id, id)) return *e->object && mui_obj_valid(*e->object) ? *e->object : NULL;
    return NULL;
}

bool muis_element_get(const char *id, const char *n, int32_t *number, const char **text)
{
    mui_obj_t *o = ui_element(id);
    if (!o) return false;
    if (!strcmp(n, "x")) *number = o->rect.x;
    else if (!strcmp(n, "y")) *number = o->rect.y;
    else if (!strcmp(n, "w")) *number = o->rect.w;
    else if (!strcmp(n, "h")) *number = o->rect.h;
    else if (!strcmp(n, "hidden")) *number = (o->flags & MUI_F_HIDDEN) != 0;
    else if (!strcmp(n, "enabled")) *number = !(o->flags & MUI_F_DISABLED);
#if MUI_USE_OPACITY
    else if (!strcmp(n, "opacity")) *number = mui_obj_opacity(o);
#endif
#if MUI_USE_DIALOG
    else if (!strcmp(n, "choice") && mui_is_dialog(o)) *number = mui_dialog_choice(o);
#endif
    else if (!strcmp(n, "text")) {
        *text = NULL;
#if MUI_USE_TEXTAREA
        if (mui_is_textarea(o)) *text = mui_textarea_text(o);
#endif
#if MUI_USE_LABEL
        if (mui_is_label(o)) *text = mui_label_text(o);
#endif
#if MUI_USE_BUTTON
        if (mui_is_button(o)) *text = mui_button_text(o);
#endif
#if MUI_USE_TEXTFIELD
        if (mui_is_textfield(o)) *text = mui_textfield_text(o);
#endif
        return *text != NULL;
    }
#if MUI_USE_CHECKBOX
    else if (!strcmp(n, "checked") && mui_is_checkbox(o)) *number = mui_checkbox_checked(o);
#endif
#if MUI_USE_TOGGLE
    else if (!strcmp(n, "checked") && mui_is_toggle(o)) *number = mui_toggle_on(o);
#endif
#if MUI_USE_SLIDER
    else if (!strcmp(n, "value") && mui_is_slider(o)) *number = mui_slider_value(o);
#endif
#if MUI_USE_PROGRESS
    else if (!strcmp(n, "value") && mui_is_progress(o)) *number = mui_progress_value(o);
#endif
#if MUI_USE_TABVIEW
    else if (!strcmp(n, "selected") && mui_is_tabview(o)) *number = mui_tabview_selected(o);
#endif
#if MUI_USE_LISTBOX
    else if (!strcmp(n, "selected") && mui_is_listbox(o)) *number = mui_listbox_selected(o);
#endif
#if MUI_USE_COMBOBOX
    else if (!strcmp(n, "selected") && mui_is_combobox(o)) *number = mui_combobox_selected(o);
#endif
#if MUI_USE_ROLLER
    else if (!strcmp(n, "selected") && mui_is_roller(o)) *number = mui_roller_selected(o);
#endif
#if MUI_USE_RADIO
    else if (!strcmp(n, "checked") && mui_is_radio(o)) *number = mui_radio_selected(o);
#endif
#if MUI_USE_ARC
    else if (!strcmp(n, "value") && mui_is_arc(o)) *number = mui_arc_value(o);
#endif
#if MUI_USE_SCROLLBAR
    else if (!strcmp(n, "value") && mui_is_scrollbar(o)) *number = mui_scrollbar_value(o);
#endif
    else return false;
    return true;
}

bool muis_element_set(const char *id, const char *n, int32_t v, const char *text)
{
    mui_obj_t *o = ui_element(id);
    if (!o) return false;
    int32_t was = 0;                /* bindings write on every tick, so skip what changes nothing */
    const char *old = NULL;
    if (muis_element_get(id, n, &was, &old) && (text ? old && !strcmp(old, text) : !old && was == v)) return true;
    if (text) {
        if (strcmp(n, "text")) return false;
#if MUI_USE_LABEL
        if (mui_is_label(o)) { mui_label_set_text(o, text); return true; }
#endif
#if MUI_USE_BUTTON
        if (mui_is_button(o)) { mui_button_set_text(o, text); return true; }
#endif
#if MUI_USE_TEXTFIELD
        if (mui_is_textfield(o)) { mui_textfield_set(o, text); return true; }
#endif
#if MUI_USE_TEXTAREA
        if (mui_is_textarea(o)) { mui_textarea_set(o, text); return true; }
#endif
        return false;
    }
    if (!strcmp(n, "x")) mui_obj_set_pos(o, (int16_t)v, o->rect.y);
    else if (!strcmp(n, "y")) mui_obj_set_pos(o, o->rect.x, (int16_t)v);
    else if (!strcmp(n, "w")) mui_obj_set_size(o, (int16_t)v, o->rect.h);
    else if (!strcmp(n, "h")) mui_obj_set_size(o, o->rect.w, (int16_t)v);
    else if (!strcmp(n, "hidden")) mui_obj_set_hidden(o, v != 0);
    else if (!strcmp(n, "enabled")) mui_obj_set_enabled(o, v != 0);
#if MUI_USE_OPACITY
    else if (!strcmp(n, "opacity")) mui_obj_set_opacity(o, (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v));
#endif
#if MUI_USE_CHECKBOX
    else if (!strcmp(n, "checked") && mui_is_checkbox(o)) mui_checkbox_set(o, v != 0);
#endif
#if MUI_USE_TOGGLE
    else if (!strcmp(n, "checked") && mui_is_toggle(o)) mui_toggle_set(o, v != 0);
#endif
#if MUI_USE_SLIDER
    else if (!strcmp(n, "value") && mui_is_slider(o)) mui_slider_set(o, (int16_t)v);
#endif
#if MUI_USE_PROGRESS
    else if (!strcmp(n, "value") && mui_is_progress(o)) mui_progress_set(o, (int16_t)v);
#endif
#if MUI_USE_TABVIEW
    else if (!strcmp(n, "selected") && mui_is_tabview(o)) mui_tabview_select(o, (uint8_t)v);
#endif
#if MUI_USE_LISTBOX
    else if (!strcmp(n, "selected") && mui_is_listbox(o)) mui_listbox_select(o, (int16_t)v);
#endif
#if MUI_USE_COMBOBOX
    else if (!strcmp(n, "selected") && mui_is_combobox(o)) mui_combobox_select(o, (int16_t)v);
#endif
#if MUI_USE_ROLLER
    else if (!strcmp(n, "selected") && mui_is_roller(o)) mui_roller_select(o, (int16_t)v);
#endif
#if MUI_USE_RADIO
    else if (!strcmp(n, "checked") && mui_is_radio(o)) { if (v) mui_radio_select(o); }    /* another one clears it */
#endif
#if MUI_USE_ARC
    else if (!strcmp(n, "value") && mui_is_arc(o)) mui_arc_set(o, (int16_t)v);
#endif
#if MUI_USE_SCROLLBAR
    else if (!strcmp(n, "value") && mui_is_scrollbar(o)) mui_scrollbar_set(o, (int16_t)v);
#endif
    else return false;
    return true;
}

