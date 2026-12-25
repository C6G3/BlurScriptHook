# Libraries built into the plugin

| Folder | What for | Version | Licence |
| --- | --- | --- | --- |
| `imgui` | the console window ([Dear ImGui](https://github.com/ocornut/imgui)) | 1.91.9b | MIT, `imgui/LICENSE.txt` |
| `minhook` | stepping into functions of the game ([MinHook](https://github.com/TsudaKageyu/minhook)) | 1.3.4 | BSD 2-clause, `minhook/LICENSE.txt` |

Only the files the plugin needs are here; they are unchanged.

The zip for the game also has `dinput8.dll`, the 32-bit [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader)
v7.8.0 (MIT, `ultimate-asi-loader/LICENSE.txt`). It isn't here: `tools/get_loader.ps1` takes it out of its official release.
