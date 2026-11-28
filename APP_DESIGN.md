# App design guide

Use this guide when creating or changing my desktop apps. PieMenu's settings
editor is the visual reference: compact, quiet, dark gray, with rounded groups
and restrained blue accents. Apply this visual language to the app's own content
and controls while preserving the platform's expected window behavior.

This is a portable design specification. Give it to a developer or coding agent
alongside an app request. It describes appearance and layout; it does not require
PieMenu's features, fixed window size, or radial menu in other apps.

## Colors

These values come from PieMenu's editor in `src/main.cpp`.
Use named theme tokens so every component shares the same palette.

| Token | Hex | Use |
| --- | --- | --- |
| `background` | `#2E2E2E` | Window content background and gutters |
| `surface` | `#3B3B3B` | Group cards and preview containers |
| `surface-border` | `#4C4C4C` | Subtle group card outline |
| `field` | `#545454` | Editable text and number fields; unchecked checkbox |
| `dropdown` | `#282828` | Closed dropdown and open option list background |
| `text` | `#E0E0E0` | Labels, values, headings, hints, and icons |
| `accent` | `#4772B3` | Primary action, selection, checked checkbox, field focus border |
| `button` | `#505050` | Secondary button background |
| `button-hover` | `#606060` | Secondary button hover |
| `primary-hover` | `#5382C4` | Primary button hover |
| `button-pressed` | `#3E5E8C` | Pressed button background |
| `button-focus` | `#8CAAD2` | Keyboard focus outline on buttons |

Keep backgrounds neutral. Blue identifies an action, selection, or focus; avoid
using it as a large decorative surface. Use solid fills and subtle outlines.
Avoid gradients, glass effects, heavy shadows, and pure black or white surfaces.

PieMenu currently uses the same text color for hints and labels. Give hints lower
emphasis through placement and wording rather than introducing arbitrary grays.
Disabled and error colors are not defined by the reference. If a new app needs
them, add explicit semantic tokens and pair their styling with readable text or
an icon; do not imply that these additional colors came from PieMenu.

## Typography

- Use **Roboto Flex**, regular, **11 pt** (approximately **14.67 logical px**).
  Bundle `assets/fonts/RobotoFlex.ttf` with the app so the typeface does not depend on a system installation. Keep the font license with distributed builds. Native system chrome and system dialogs retain the platform font.
- Group titles use the same size with **semibold** weight.
- Keep headings modest. This is a working utility interface, not a marketing page.
- Use normal sentence-style labels and short, concrete button names.
- Vertically center single-line labels, field values, and button content.
- Left-align text and center numeric values within their fields. Show the beginning of long values when loaded; allow normal horizontal scrolling while editing. Support Ctrl+A in every text field, including inline editors.
- Do not use monospaced type for ordinary labels or values.

## Measurements and spacing

All measurements below are **logical pixels at 96 DPI**, not physical screen
pixels. Scale fonts, spacing, icons, and corners together with display scaling.

| Element | Reference measurement |
| --- | --- |
| Window content outer margin | 12 px |
| Gap between neighboring group cards | 12 px |
| Group corner radius | 9 px |
| Field, button, dropdown, checkbox corner radius | 4 px |
| Group outline and control focus border | 1 px |
| Group title inset | 16 px from left, 11 px from top |
| Group content horizontal inset | Usually 12–16 px; keep it consistent within a group |
| First control row | Approximately 36–40 px below group top |
| Text and number field height | 26 px |
| Standard button height | 28 px |
| Form row start-to-start spacing | 38 px, leaving 12 px between 26 px fields |
| Label-to-field gap | 12 px |
| Dropdown text inset | 8 px left; reserve approximately 27 px at right for chevron |
| Text field horizontal inset | Approximately 8 px, including rounded frame padding |
| Checkbox box | 15 × 15 px |
| Checkbox label start | 23 px from control left |
| Button icon size / icon-to-text gap | 14 px / 7 px |

The reference uses 340 px group columns in a 716 px wide editor. These are
examples of comfortable density, not mandatory dimensions for every app.

## Layout and alignment

- Organize settings into named group cards, one topic per card.
- Left align group titles on a consistent inset. Keep titles inside the card.
- Use two columns for a form row: a **right-aligned label on the left** and a
  control on the right. Vertically center the label against the control.
- Use one label width and one field start position throughout a group. Do not
  place each field immediately after its individual label's text width.
- Align the right edges of fields within each group. Make matching controls equal
  in width and height. PieMenu commonly uses 100 px labels and 196 px fields;
  longer labels use 120 px labels and 180 px fields.
- Align checkboxes and helper text with the **field column**, not the label column.
- Keep helper text directly below its associated control. Allow it to wrap when
  needed rather than colliding with another row.
- Align group edges to a shared page grid. Adjacent groups may have different
  heights, but keep their gutters consistent.
- Keep local actions at the bottom of their own group. Keep global actions in a
  bottom row: secondary actions on the left, the primary action on the right.
- For editor-and-preview screens, place the preview beside the settings and place
  selected-item properties near the preview. Give the preview a group container.

For smaller windows or longer translations, adapt the layout: stack group
columns, allow labels above fields if necessary, and enable scrolling before
clipping controls. These are extension rules for other apps; PieMenu's current
editor itself uses fixed positions.

## Component appearance and behavior

**Group cards:** Use `surface` over `background`, a 9 px radius, and a subtle
`surface-border` outline. Let spacing and the semibold title explain the grouping.
Do not add ornamental title bars or shadows.

**Text and number fields:** Use `field` fill, `text` content, and 4 px corners.
The resting border matches the fill. Focus replaces it with a thin `accent`
outline without changing the control's dimensions. Keep real labels outside
fields; placeholders must not be the only labels.

**Dropdowns:** Use the darker `dropdown` fill with a small downward chevron at
the right. Match form alignment and visual height to neighboring fields. Options
use the same dark background; a selected option uses `accent`. Shorten a long
closed value with an ellipsis when space is constrained.

**Buttons:** Use `button` for secondary actions and `accent` for the main action.
Use the hover and pressed colors from the table. Center the complete icon-and-text
pair together. Keep keyboard focus visible with `button-focus`. Prefer one primary
action per screen or dialog. Destructive actions are secondary by default; use
clear wording rather than making every action blue.

**Checkboxes:** Use a small rounded square filled with `field` when unchecked
and `accent` when checked, with a light check mark. Put the label to the right
and make the whole labeled row clickable. Show a visible focus outline.

**Icons:** Use simple line icons in `text`, with consistent stroke weight.
Pair unfamiliar icons with text. Avoid decorative icons next to every label.

**Interaction extensions:** Preserve keyboard navigation and visible focus in new
apps. Ensure text remains readable in every state. Identify errors with a useful
message next to the relevant input, preserve entered values, and explain how to
fix the problem. These are behavior requirements for new work, not a claim that
the reference already implements every state.

## PieMenu-specific overlay

The floating radial menu has its own customizable palette. Do not substitute
these colors for the settings editor's theme:

| Role | Default hex |
| --- | --- |
| Radial item card background | `#1D2027` |
| Radial item text | `#EDEFF4` |
| Radial item accent | `#456FDC` |

Its surrounding background is transparent. Card labels are centered. Selected
cards blend 80% card background with 20% accent and receive an accent outline.
Use this treatment only for a corresponding floating menu or preview, rather
than as the default style of ordinary app forms.

## Review before delivery

- Are backgrounds, cards, fields, dropdowns, and blue accents using these tokens?
- Do label ends, field starts, field ends, and group edges line up?
- Are corners, control heights, row spacing, and gutters consistent?
- Are focus, hover, pressed, and selected states visible without moving content?
- Are labels and values readable at larger display scaling and with long content?
- Does the screen retain the compact, quiet character of PieMenu's editor?

When adapting this guide, preserve the visual system and fit the layout to the
actual task. Do not copy unrelated PieMenu features or silently restyle an entire
existing application when only one component was requested.
