#ifndef PLATFORM_SYSFILE_H
#define PLATFORM_SYSFILE_H

#include <stdint.h>

#define SYSFILE_BLOCK_SIZE 512
#define SYSFILE_BLOCKS 36

typedef union sysfile_block_t {
	uint32_t crc;
	uint8_t data[SYSFILE_BLOCK_SIZE];
} sysfile_block_t;

typedef union sysfile_nvram {
	struct {
		sysfile_block_t block[SYSFILE_BLOCKS];
		sysfile_block_t backup[SYSFILE_BLOCKS];
	};
	uint8_t data[SYSFILE_BLOCK_SIZE*SYSFILE_BLOCKS];
} sysfile_image_t;

int sysfile_image_load(const char *filename, sysfile_image_t *image);
int sysfile_image_save(const char *filename, sysfile_image_t *image);
int sysfile_image_ensure_integrity(sysfile_image_t *image);
int sysfile_block_ensure_integrity(sysfile_image_t *image, int index);
uint32_t sysfile_block_crc(sysfile_block_t *block);

#endif
