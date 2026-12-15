#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long get_file_size(FILE *fp)
{
    long size;

    if (fseek(fp, 0, SEEK_END) != 0) {
        return -1;
    }

    size = ftell(fp);

    if (size < 0) {
        return -1;
    }

    if (fseek(fp, 0, SEEK_SET) != 0) {
        return -1;
    }

    return size;
}

int main(int argc, char **argv)
{
    const char *path;
    const char *old_name;
    const char *new_name;
    FILE *fp;
    unsigned char *data;
    long size;
    size_t old_len;
    size_t new_len;
    size_t count;
    long i;

    if (argc != 4) {
        fprintf(stderr, "usage: %s <file> <old_name> <new_name>\n", argv[0]);
        return 2;
    }

    path = argv[1];
    old_name = argv[2];
    new_name = argv[3];
    old_len = strlen(old_name);
    new_len = strlen(new_name);

    if (old_len != new_len) {
        fprintf(stderr, "old and new import names must have identical length\n");
        return 2;
    }

    fp = fopen(path, "rb");

    if (fp == NULL) {
        perror(path);
        return 1;
    }

    size = get_file_size(fp);

    if (size < 0) {
        fprintf(stderr, "%s: failed to get file size\n", path);
        fclose(fp);
        return 1;
    }

    data = malloc((size_t) size);

    if (data == NULL) {
        fprintf(stderr, "%s: out of memory\n", path);
        fclose(fp);
        return 1;
    }

    if (fread(data, 1, (size_t) size, fp) != (size_t) size) {
        fprintf(stderr, "%s: failed to read file\n", path);
        free(data);
        fclose(fp);
        return 1;
    }

    fclose(fp);

    count = 0;

    for (i = 0; i <= size - (long) old_len; i++) {
        if (memcmp(data + i, old_name, old_len) == 0) {
            memcpy(data + i, new_name, new_len);
            count++;
            i += (long) old_len - 1;
        }
    }

    if (count == 0) {
        fprintf(stderr, "%s: import name '%s' not found\n", path, old_name);
        free(data);
        return 1;
    }

    fp = fopen(path, "wb");

    if (fp == NULL) {
        perror(path);
        free(data);
        return 1;
    }

    if (fwrite(data, 1, (size_t) size, fp) != (size_t) size) {
        fprintf(stderr, "%s: failed to write file\n", path);
        free(data);
        fclose(fp);
        return 1;
    }

    fclose(fp);
    free(data);

    printf("%s: replaced %zu occurrence(s) of %s with %s\n",
            path,
            count,
            old_name,
            new_name);

    return 0;
}
