# MP3 Tag Reader and Editor in C

![MP3 Tag Reader and Editor in C](mp3-tag-reader-cover.png)

A command-line learning project from my embedded systems training at Emertxe. It reads song details from an MP3 file and edits an existing field inside its ID3v2.3.0 tag.

I am working through the C file-handling and binary-format concepts used in this project. The source is split into a command-line entry point, a reader, and an editor.

## What it does

- Displays the title, artist, album, year, content type/genre, and comment.
- Finds fields by their frame IDs, such as `TIT2` for a title.
- Replaces a value if it fits inside the existing frame.
- Provides usage instructions and a `--help` command.

## Build and run

Use GCC on Linux or WSL. Run these commands in the folder containing the source files.

```bash
gcc -Wall -Wextra -std=c11 main.c mp3view.c mp3edit.c -o mp3reader
./mp3reader --help
./mp3reader -v your-song.mp3
```

Use an MP3 with an **ID3v2.3.0** tag. An `.mp3` filename alone does not tell you which tag version it has.

The editor writes directly to the file. Make a copy before trying an edit.

```bash
cp your-song.mp3 working-copy.mp3
./mp3reader -e -t "New Title" working-copy.mp3
./mp3reader -v working-copy.mp3
```

Put text containing spaces inside quotes. Replacement text must fit in the field's existing byte capacity.

| Option | Field | ID3 frame |
| --- | --- | --- |
| `-t` | Title | `TIT2` |
| `-a` | Artist | `TPE1` |
| `-A` | Album | `TALB` |
| `-y` | Year | `TYER` |
| `-m` | Content type / genre | `TCON` |
| `-c` | Comment | `COMM` |

For example, `./mp3reader -e -y "2026" working-copy.mp3` updates the year when that frame exists and has enough room.

## Files

| File | Purpose |
| --- | --- |
| `main.c` | Checks command-line arguments and calls the requested operation. |
| `mp3view.c` | Reads the ID3 header and frames, then displays six fields. |
| `mp3edit.c` | Finds an existing frame and overwrites its text. |
| `mp3_tag_reader.h` | Declares the reader and editor functions. |
| `documentation.txt` | Explains the file layout, program flow, and each function. |

## Scope and current limits

- Supports ID3v2.3.0. ID3v1, v2.2, and v2.4 are outside this version.
- Handles encoding `00` and BOM-marked UTF-16 encoding `01`. For `00`, raw text bytes are displayed, so non-ASCII text may depend on the terminal encoding. UTF-16 values are converted to UTF-8 for display.
- Replacement text for UTF-16 fields is limited to ASCII characters. Use plain English text for the editing examples.
- Edits an existing field in place. It cannot add missing fields or expand frames. A shorter value is followed by zero bytes to clear the old text.
- The editor uses a 1,024-byte frame buffer. Displayed values use 256-byte text buffers, including the string terminator.
- Tags using unsynchronisation or an extended header are rejected. Special frame flags such as compression and encryption are not handled. Use ordinary, uncompressed text frames.
- A file-write failure could leave a partial edit. Keep an original copy.
- The reader and editor return `void`, so their error messages do not always produce a nonzero process exit status.

This repository contains the source and documentation. Supply your own MP3 for testing.

## Checks run before sharing

Built with GCC using `-Wall -Wextra -std=c11` on WSL with no warnings. Checked help, missing arguments, an invalid edit option, viewing all six fields, and editing each field on separate copies of the available sample. Each edited copy kept the same file length and identical bytes after the ID3 tag. An oversized title was rejected without changing that copy. These checks cover the sample used, not every possible MP3 or ID3 layout.

## Credits

Abdul Rahman A. Developed during my learning at Emertxe Information Technologies. Thank you to my mentors, Vikas A and Nandini Patil, for their guidance and encouragement.
