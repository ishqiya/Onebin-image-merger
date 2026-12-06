//onebin tool for image merging for flashing.

#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h> 
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include "list.h"


#define ONEBIN_VERSION			"v2.3"
//#define ONEBIN_DEBUG

#ifdef ONEBIN_DEBUG
	#define debug(fmt, args...)	printf(fmt, ##args)
#else
	#define debug(fmt, args...)
#endif

static void show_usage(const char *n) {
	fprintf(stderr,
		"This tool merges multiple binary images into a single output image.\n"
		"\n"
		"Usage: %s -f <image_file> <address> ... -o <output_file>\n"
		"\n"
		"Options:\n"
		"\t-f     Input image file with its load address (can repeat)\n"
		"\t-o     Output filename (required)\n"
		"\n"
		"Example:\n"
		"  %s -f boot.bin 0x0 -f kernel.bin 0x80000 -f rootfs.bin 0x1000000 -o final_image.bin\n"
		"\n", n, n);
}


const char *output_file_name		= NULL;		/* target output file */
int output_handle			= 0;

//image structure
struct image_file {
	char			*name;
	unsigned int		address;
	struct	list_head	list;
};

LIST_HEAD(head);

/*
 *
 * add one file to file list
 *
 */
static int add_to_file_list(char *file_name, unsigned int file_address) {
	struct image_file *image;
	struct list_head *iterator;
	int added = 0;

	list_for_each(iterator, &head) {
		struct image_file *entry = list_entry(iterator, struct image_file, list);
		if (file_address == entry->address) {
			fprintf(stderr, "Duplicate address 0x%08X\n", file_address);
			return 1;
		}
	}

	image = (struct image_file *)malloc(sizeof(struct image_file));
    if (!image) {
	fprintf(stderr, "Memory allocation failed\n");
	return 1;
}

	image->name = strdup(file_name); 
	image->address = file_address;

	list_for_each(iterator, &head) {
		struct image_file *entry = list_entry(iterator, struct image_file, list);
		if (file_address < entry->address) {
			list_add_tail(&image->list, iterator);
			added = 1;
			break;
		}
	}
	if (!added)
		list_add_tail(&image->list, &head);

	return 0;
}


/*
 *
 * add one file to file list
 *
 */
static void clear_file_list() {
    struct list_head *iterator, *tmp;
    list_for_each_safe(iterator, tmp, &head) {
        struct image_file *entry = list_entry(iterator, struct image_file, list);
        list_del(iterator);
        free(entry->name);  // free file name if strdup used
        free(entry);
    }
}


/*
 *
 * Hendle files and write data
 *
 */
 static int file_write_out(const char *path) {
	unsigned char buf[4096];
	ssize_t r;

	int fd = open(path, O_RDONLY);
	if (fd < 0) {
		fprintf(stderr, "Unable to open input file: %s\n", path);
		return 1;
	}

	while ((r = read(fd, buf, sizeof(buf))) > 0) {
		if (write(output_handle, buf, r) != r) {
			perror("Write failed");
			close(fd);
			return 1;
		}
	}

	if (r < 0) {
		perror("Read failed");
		close(fd);
		return 1;
	}

	close(fd);
	return 0;
}



/*
 *
 * Check Parameters
 *
 */
static int check_parameters(int error_out) {
	struct list_head *iterator;
	int input_count = 0;

	list_for_each(iterator, &head) {
		input_count++;
	}

	if (input_count == 0) {
		fprintf(stderr, "No input files specified\n");
		error_out |= 1;
	}

	if (output_file_name == NULL) {
		fprintf(stderr, "Output file not specified\n");
		error_out |= 1;
	}

	return error_out;
}


	
      
//display input information

static void show_input_summary() {
	int i = 0;
	struct list_head *iterator;

	printf("\nInput Files:\n");
	printf("--------------------------------------------------\n");
	printf(" No. |     Address     |     File Name\n");
	printf("--------------------------------------------------\n");
	list_for_each(iterator, &head) {
		struct image_file *img = list_entry(iterator, struct image_file, list);
		printf(" %3d |  0x%08X  |  %s\n", i++, img->address, img->name);
	}
	printf("--------------------------------------------------\n\n");
}

static int generate_onebin() {
    struct list_head *iterator;
    size_t curr_offset = 0;
    unsigned int file_addr, base_address = 0;
    int i = 0;
    //check for 0x0 address
    int zero_address_present=0;
    list_for_each(iterator, &head) {
        struct image_file *img = list_entry(iterator, struct image_file, list);
        if(img->address== 0x0){
            zero_address_present=1;
            break;
        }
    }
    if(zero_address_present){
        base_address=0;
        printf("One of the file has 0x0 address, merging will automatically start from 0x0.\n\n");
    }
    else{
    printf(" WARNING:Your starting address is not 0x0,do you want to start padding from address 0x0? (y/n): ");
    char choice = getchar();
    while (getchar() != '\n'); // clear input buffer

    if (choice == 'n' || choice == 'N') {
        // get the address of the first file in the list
        if (!list_empty(&head)) {
            struct image_file *first = list_entry(head.next, struct image_file, list);
            base_address = first->address;
        }
    }

    else {
        base_address = 0;  // default
    }
    }
    printf("Generating merged image starting from address: 0x%X\n\n", base_address);

    // Open output file
    output_handle = open(output_file_name, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (output_handle < 0) {
        perror("Failed to open output file");
        return 1;
    }

    curr_offset = 0;

    list_for_each(iterator, &head) {
        struct image_file *img = list_entry(iterator, struct image_file, list);
        file_addr = img->address;

        // Adjust target offset relative to base address
        size_t target_offset = file_addr - base_address;

        printf("[%d] Appending file: %s at 0x%X (offset 0x%zX in image)\n",
               i++, img->name, file_addr, target_offset);

        // Check for overlap
        if (target_offset < curr_offset) {
            fprintf(stderr,
                "Error: %s at 0x%X overlaps with previously written data ending at 0x%zX\n",
                img->name, file_addr, base_address + curr_offset);
            close(output_handle);
            return 1;
        }

        // Fill gap with 0xFF if needed
        if (target_offset > curr_offset) {
            size_t gap = target_offset - curr_offset;
            unsigned char fill_buf[4096];
            memset(fill_buf, 0xFF, sizeof(fill_buf));

            while (gap > 0) {
                size_t fill = (gap > sizeof(fill_buf)) ? sizeof(fill_buf) : gap;
                if (write(output_handle, fill_buf, fill) != (ssize_t)fill) {
                    perror("Padding write failed");
                    close(output_handle);
                    return 1;
                }
                gap -= fill;
                curr_offset += fill;
            }
        }

        // Write file contents
        if (file_write_out(img->name)) {
            fprintf(stderr, "Failed to write file: %s\n", img->name);
            close(output_handle);
            return 1;
        }

        // Update current offset
        off_t new_offset = lseek(output_handle, 0, SEEK_CUR);
        if (new_offset == (off_t)-1) {
            perror("lseek failed");
            close(output_handle);
            return 1;
        }
        curr_offset = (size_t)new_offset;

        printf("    ---> Done\n\n");
    }

    close(output_handle);
    return 0;
}


/*
 *
 * main
 *
 */

int main(int argc, char *argv[]) {
    if (argc == 1) {
        show_usage(argv[0]);
        return 0;
    }

    char *file_name = NULL;
    unsigned int file_address = 0;
    int i = 1;

    while (i < argc) {
        if (strcmp(argv[i], "-f") == 0) {
            if (i + 2 >= argc) {
                fprintf(stderr, "Missing file or address after -f\n");
                show_usage(argv[0]);
                return 1;
            }
            file_name = argv[++i];
            file_address = strtoul(argv[++i], NULL, 0);
            if (add_to_file_list(file_name, file_address)) {
                fprintf(stderr, "Error adding file: %s\n", file_name);
                clear_file_list();
                return 1;
            }
        } else if (strcmp(argv[i], "-o") == 0) {
            if (++i >= argc) {
                fprintf(stderr, "Missing output file name\n");
                show_usage(argv[0]);
                return 1;
            }
            output_file_name = argv[i];
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            show_usage(argv[0]);
            return 1;
        }
        i++;
    }

    //Check correctness of all required parameters
    if (check_parameters(0)) {
        show_usage(argv[0]);
        clear_file_list();
        return 1;
    }
    show_input_summary();

    
    if (generate_onebin() != 0) {
        clear_file_list();
        return 1;
    }

    clear_file_list();
    printf("Image merging via new OneBin tool done.\n");
    return 0;
}

