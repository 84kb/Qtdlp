# Release Workflow

Use one command to run build + deploy and optionally create a zip package.

## Commands

```bat
release.cmd msvc --zip
release.cmd mingw --zip
release.cmd msvc --run
```

Shortcuts:

```bat
release_msvc.cmd --zip
release_mingw.cmd --zip
release_msvc.cmd --run
```

## Options

- `--zip` or `-z`: create a timestamped archive under `dist\`.
- `--skip-build`: skip build and only run deploy/packaging.
- `--run` or `-r`: launch `Qtdlp.exe` after deploy/packaging.
- `--help`: show usage.

## Output

- MSVC deploy folder: `dist\Qtdlp-msvc\`
- MinGW deploy folder: `dist\Qtdlp\`
- Zip archive: `dist\Qtdlp-<toolchain>-yyyyMMdd-HHmmss.zip`
