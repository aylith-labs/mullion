# Fonts

A profile has one font, at **Appearance → Font face**. Bold text, italic text and any characters you
name can have another one.

Names are those of installed fonts, as Windows lists them at **Settings → Personalization → Fonts**.

## Bold and italic text

Choose a font, a weight or both at **Appearance → Bold and italic fonts**, for bold text, italic text
and text that is both. In `settings.json` they are part of the profile's `font`:

```json
"font": {
    "face": "Cascadia Code",
    "boldWeight": 600,
    "italicFace": "Victor Mono",
    "boldItalicFace": "Victor Mono"
}
```

| Setting | Without it |
|---|---|
| `boldFace` `italicFace` `boldItalicFace` | The font of all other text |
| `boldWeight` | 700 |
| `italicWeight` | The weight of all other text |
| `boldItalicWeight` | The weight of bold text |

A weight is a number from 100, thin, to 990. 400 is normal and 700 is bold.

If the font you choose has no bold or italic letters, its regular ones are used. That is a way to
turn slanted text off: choose a font without italics, or one that marks them in its own manner.

**Bold text looks the same as before?** Programs ask for "intense" text, and Mullion shows it in
brighter colors unless **Intense text style** says **Bold font**.

## Certain characters

Icons often come from one font and text from another. At **Appearance → Fonts for certain
characters**, write one font per line: the characters, an equals sign, and the name of the font.

```
U+E000-U+F8FF=Symbols Nerd Font Mono
U+2600-U+27BF, U+1F300-U+1FAFF = Segoe UI Emoji
U+3040-U+30FF, U+4E00-U+9FFF = BIZ UDGothic
```

In `settings.json` it is a list in the profile's `font`:

```json
"ranges": ["U+E000-U+F8FF=Symbols Nerd Font Mono"]
```

- If two lines have the same character, the first one counts.
- A character that the font doesn't have is shown in the usual font.
- These lines win over **Builtin glyphs**, so box-drawing characters can come from a font again.
- The size of a character's cell doesn't change. A wide symbol may be cut off if a program gives it
  one cell only. Fonts with "Mono" in their name are made to fit.
