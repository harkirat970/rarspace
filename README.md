# RarSpace for Windows 11 x64

Run RarSpace.exe without installation. Use an updated Windows 11 system with archiveint.dll. The app relies on Windows internal archive exports, which can differ across builds.

1. Drop one local archive on the window or click Browse.
2. Wait for the full test pass. The file list and estimated free space appear after decoding finishes.
3. Leave the checkbox off to keep the archive. If the file is replaceable and space is tight, select Reuse disk space and review the revised estimate. Confirm permanent deletion only if you can afford to lose the original.
4. Click Extract. The destination is a new sibling directory named after the archive with .extracted appended. Existing directories are never merged. Use Open folder when done.

## Risks and limits

Space reuse is experimental. During the second pass, the program flushes written output and frees 8 MiB NTFS ranges after their last observed read, then deletes the source at completion. The decoder can still have content in RAM. There is no undo or resume. A crash, disk error, interrupted power or unexpected read order can destroy the source and leave incomplete output. Keep a separate backup. Avoid cloud-synced folders. Use trusted archives only.

A completely full drive cannot work. The estimate includes a 16 MiB reserve, entry overhead and the measured peak output minus reclaimable blocks. Actual filesystem overhead, other apps and compression ratios can change the space needed. A 5 GiB archive expanding to 9 GiB requires at least 4 GiB extra plus working room.

Space reuse requires an eligible single regular file on local fixed NTFS, enough reusable blocks and exclusive write access. Sparse, compressed, encrypted, read-only and multiply linked source files are excluded. Supported formats depend on Windows and include RAR, ZIP, 7z, TAR and compressed TAR. Some solid archives or codecs may fail. No split volumes, passwords, links, special files or long output paths. Only file data and directory structure are extracted. Permissions, timestamps and other metadata are not preserved.

## Build

Run build.cmd in a Windows command prompt with MSYS2 UCRT64 g++ and windres on PATH. The program is native C++20 and unsigned. No separate WinRAR or 7-Zip installation is required.

## Checks

Disposable archives with a 36 MiB random payload in RAR5 (stored), ZIP, 7z, TAR and TAR.GZ each released 32 MiB during extraction. SHA-256 of each restored payload matched. A small ZIP was extracted with the original retained. ZIP fixtures with bad CRC, path traversal and case collisions were rejected. These checks did not simulate an actually full disk or a power failure.
