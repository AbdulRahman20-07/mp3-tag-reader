#include <stdio.h>
#include <string.h>
#include "mp3_tag_reader.h"

/* Show the commands the program understands. */
void showUsage(char *programName)
{
    printf("\nUsage:\n");
    printf("  %s -v file.mp3\n", programName);
    printf("  %s -e -t/-a/-A/-y/-m/-c new_value file.mp3\n", programName);
    printf("  %s --help\n\n", programName);
}

/* Explain what each command option does. */
void showHelp(char *programName)
{
    printf("\nMP3 Tag Reader and Editor (ID3v2.3)\n");
    printf("  -v             View MP3 details\n");
    printf("  -e             Edit one detail\n");
    printf("  -t             Change the title\n");
    printf("  -a             Change the artist\n");
    printf("  -A             Change the album\n");
    printf("  -y             Change the year\n");
    printf("  -m             Change the content type\n");
    printf("  -c             Change the comment\n");
    printf("  --help         Show this help\n");
    showUsage(programName);
}

/* Return 1 only when the edit option is one this project supports. */
int isValidEditOption(char *editOption)
{
    return strcmp(editOption, "-t") == 0 ||
           strcmp(editOption, "-a") == 0 ||
           strcmp(editOption, "-A") == 0 ||
           strcmp(editOption, "-y") == 0 ||
           strcmp(editOption, "-m") == 0 ||
           strcmp(editOption, "-c") == 0;
}

/* Check the file name ending; the MP3 contents will be checked in the reader. */
int hasMp3Extension(char *fileName)
{
    char *extension = strrchr(fileName, '.');

    if (extension == NULL)
    {
        return 0;
    }

    return strcmp(extension, ".mp3") == 0;
}

/* main reads the command and sends the request to the right part. */
int main(int argc, char *argv[])
{
    /* Help is valid only when it is the only option. */
    if (argc == 2 && strcmp(argv[1], "--help") == 0)
    {
        showHelp(argv[0]);
        return 0;
    }

    /* With no options, explain the correct command format. */
    if (argc == 1)
    {
        fprintf(stderr, "ERROR: No command was given.\n");
        showUsage(argv[0]);
        return 1;
    }

    /* The view command needs the option and one MP3 file name. */
    if (strcmp(argv[1], "-v") == 0)
    {
        if (argc != 3)
        {
            fprintf(stderr, "ERROR: View needs one MP3 file name.\n");
            showUsage(argv[0]);
            return 1;
        }

        if (!hasMp3Extension(argv[2]))
        {
            fprintf(stderr, "ERROR: The file name must end in .mp3.\n");
            return 1;
        }

        viewMp3File(argv[2]);
        return 0;
    }

    /* The edit command needs an edit option, new value, and MP3 file name. */
    if (strcmp(argv[1], "-e") == 0)
    {
        if (argc != 5)
        {
            fprintf(stderr, "ERROR: Edit needs a field, new value, and MP3 file.\n");
            showUsage(argv[0]);
            return 1;
        }

        if (!isValidEditOption(argv[2]))
        {
            fprintf(stderr, "ERROR: Invalid edit option.\n");
            showUsage(argv[0]);
            return 1;
        }

        if (!hasMp3Extension(argv[4]))
        {
            fprintf(stderr, "ERROR: The file name must end in .mp3.\n");
            return 1;
        }

        editMp3File(argv[2], argv[3], argv[4]);
        return 0;
    }

    /* Any other first option is not part of this program. */
    fprintf(stderr, "ERROR: Invalid command.\n");
    showUsage(argv[0]);
    return 1;
}
