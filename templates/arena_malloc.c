/* SPDX-License-Identifier: Apache-2.0 */
#ifndef UI_MALLOC
#define UI_MALLOC(n) malloc(n)     /* Define these to send an allocated feature to your own heap. */
#define UI_FREE(p) free(p)
#endif

