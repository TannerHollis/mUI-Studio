// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QString>

// The text that Studio writes into a user's project, from templates/ (Apache-2.0).

// A template without its first line, which holds its license.
QString tpl(const char *name);

// The license line that every generated C file starts with, followed by the text.
QString withLicense(const QString &text);

// The note under the license line of a file that also holds font, image, or other data of the user's.
inline constexpr const char *kDataLicenseNote = "/* The data keeps the license of the font or image it came from. */\n";
