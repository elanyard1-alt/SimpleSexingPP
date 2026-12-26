# Translating SimpleSexingPP / 翻译指南

SimpleSexingPP uses open, hot-reloadable UTF-8 JSON translation files so anyone can contribute a new language without compiling code.

SimpleSexingPP 使用开放、支持热重载的 UTF-8 JSON 语言包，任何人都可以直接翻译并贡献新语言，无需重新编译插件。

## How to Add a Language / 如何添加新语言

1. Navigate to `Data/SKSE/Plugins/SimpleSexingPP/lang/`.
2. Copy `en.json` and rename it to your language code (for example: `ja.json`, `ko.json`, `ru.json`, `fr.json`, `de.json`, `zh_TW.json`).
3. Open the new file in a UTF-8 editor (VS Code, Notepad++, etc.).
4. Update the `_meta` section:
   ```json
   "_meta": {
     "code": "ja",
     "name": "日本語",
     "author": "YourName",
     "version": "1.0.0"
   }
   ```
5. Translate every value inside `"strings"`. **Do NOT rename the keys.**
6. **Keep format placeholders `{}` intact!** Some strings contain one or more `{}` placeholders (e.g., `"Target: {}"`, `"Actor Queue ({} / {})"`). Keep the exact number of `{}` placeholders in each translated string. (If a translator accidentally removes or breaks a placeholder, the plugin catches the formatting error safely and falls back to the raw string without crashing.)
7. Test in-game:
   - Press `F1` to open **SKSE Menu Framework**.
   - Go to **Simple Sexing P+ → Settings**.
   - Click **Reload Languages**, then select your new language from the dropdown!

## Pull Requests / 提交翻译

- Save files as **UTF-8 without BOM**.
- Keep key order matching `en.json` so diffs stay easy to review.
- Validate JSON syntax before opening a PR (no trailing commas!).
- Missing keys automatically fall back to English (`en`).
