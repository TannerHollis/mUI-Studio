/* SPDX-License-Identifier: Apache-2.0 */
/* Call it from your main loop with the milliseconds since the last call. It runs
 * animation, script timers, and screen changes that scripts asked for. Then call
 * mui_refresh_step() or mui_refresh(). */
void ui_tick(uint32_t ms);

