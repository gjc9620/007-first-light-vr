# Scene camera assets

The archive contains the two FirstLightVR resources defined in the `source` directory. The template creates a camera, a source selector, a linear HDR texture destination and its material. The material refers to assets in the installed game by resource ID. The plugin removes the material's visible clients and keeps its mesh hidden when the eye rig is active.

| Resource | Type | Compiled SHA-256 |
| --- | --- | --- |
| `0169F4B4788791DC` | Entity template (TEMP) | `ca1c87445796f962dd6619bda29f530e7184549ba9028f89a58045913dc4929d` |
| `014C8E7506B217B0` | Entity blueprint (TBLU) | `07ad738505ef3f60ddd55a2b915dfe9bf3a43aa15c6bcb21418ae6295ca7b3c7` |

To regenerate the archive on Windows, run the command below with 64-bit Python and the KNT ResourceLib DLL from the matching ZKntSDK distribution. The generator decodes and compares each compiled graph with its JSON source before assembling the RPKG.

```powershell
py build.py --resourcelib 'C:\tools\ResourceLib_KNT.dll'
```

The released 5,098-byte archive has SHA-256 `9550f29b3b54e42d4e8b7877035962275c0dfe02469fd2898fa31c8e0176daa7`.
