# Bangla Font Support

## Bornomala

Suborno's Candidate Window and On-Screen Keyboard prefer the **Bornomala** font family when the setting **Use OS Default Bangla Font** is disabled. Enabling that setting selects Windows' **Nirmala UI** font instead.

Bornomala is not bundled or installed by the Suborno installer at present. The font should be downloaded and installed directly from the official [Codepotro Bornomala page](https://codepotro.com/font/bornomala/). This avoids redistributing a font while its available licensing information is inconsistent. The application uses normal Windows font fallback when Bornomala is not installed.

## External applications

Suborno sends Unicode text to the focused application. Notepad, Word, browsers, VS Code, and other applications retain their own font settings; selecting a layout in Suborno does not force those applications to change their font.
