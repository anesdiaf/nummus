# Nummus

Nummus is a desktop personal-finance and expense-tracking application
written in C. It uses CUI for the user interface, SQLite for storage,
and CMake for builds. The default theme is dark.

![Nummus screenshot](src/assets/screenshot.png)

## Build

Requirements:

- CMake 3.14 or newer
- A C compiler (MSVC, GCC, or Clang)
- Git
- Network access on the first build (CUI and SQLite are fetched)

Commands:

```sh
cmake -S . -B build
cmake --build build --config Release
```

On Linux or macOS, omit `--config Release` and use `cmake --build build`.

## Run

The executable is created in the build output folder:

- Windows: `build/Release/nummus.exe`
- Linux/macOS: `build/nummus`

Launch it directly. The database is created in a `database` folder next to
the executable.

## Tests

Run the test suites with CTest:

```sh
cd build
ctest -C Release
```

Or run the binaries directly:

```sh
./build/Release/nummus_tests.exe
./build/Release/nummus_service_tests.exe
```

## Data and backups

- The SQLite database is stored at `<executable folder>/database/nummus.db`.
- Backups are written to `<executable folder>/database/backups/`.
- Backup files are named `nummus-backup-YYYYMMDD-HHMMSS.db`.
- Restore uses a file dialog that opens in the backups folder. A recovery
  copy is kept before restore. Restart the app after restoring.

## Notes

- Money is stored as integer minor units. Do not edit the database by hand.
- Schema upgrades use migrations; existing data is preserved.
