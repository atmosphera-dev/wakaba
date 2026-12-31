// SPDX-FileCopyrightText: Copyright 2026 Alex Indigo
// SPDX-License-Identifier: GPL-3.0-or-later

.pragma library

// Puts these words into a text field as if nothing else had ever been in it. Undo would bring
// back what somebody typed for another profile: clear() keeps it for that, and so does a text
// that is the same as before. A field where nobody can type just now doesn't tell that it has
// something for Undo.
function replaceText(field, words) {
    if (field.text === words)
        field.text = words + " "
    field.text = words
}
