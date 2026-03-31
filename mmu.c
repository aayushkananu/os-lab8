#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include "list.h"
#include "util.h"

void TOUPPER(char *arr)
{
    for (int i = 0; i < strlen(arr); i++)
        arr[i] = toupper(arr[i]);
}

void get_input(char *args[], int input[][2], int *n, int *size, int *policy)
{
    FILE *input_file = fopen(args[1], "r");
    if (!input_file)
    {
        fprintf(stderr, "Error: Invalid filepath\n");
        fflush(stdout);
        exit(0);
    }

    parse_file(input_file, input, n, size);
    fclose(input_file);

    TOUPPER(args[2]);

    if ((strcmp(args[2], "-F") == 0) || (strcmp(args[2], "-FIFO") == 0))
        *policy = 1;
    else if ((strcmp(args[2], "-B") == 0) || (strcmp(args[2], "-BESTFIT") == 0))
        *policy = 2;
    else if ((strcmp(args[2], "-W") == 0) || (strcmp(args[2], "-WORSTFIT") == 0))
        *policy = 3;
    else
    {
        printf("usage: ./mmu <input file> -{F | B | W}\n"
               "(F=FIFO | B=BESTFIT | W=WORSTFIT)\n");
        exit(1);
    }
}

/*
 * Consolidated helper: adds a block to the free list according to policy.
 * Avoids repeating the same if-else chain in allocate and deallocate.
 *   policy 1 = FIFO     -> add to back
 *   policy 2 = BESTFIT  -> ascending by block size (smallest first)
 *   policy 3 = WORSTFIT -> descending by block size (largest first)
 */
static void add_to_free_list(list_t *freelist, block_t *blk, int policy)
{
    if (policy == 1)
        list_add_to_back(freelist, blk);
    else if (policy == 2)
        list_add_ascending_by_blocksize(freelist, blk);
    else if (policy == 3)
        list_add_descending_by_blocksize(freelist, blk);
}

/*
 * Searches the free list for the best block index per policy.
 * Done at allocation time regardless of list order, so policy
 * is always correctly applied even if list ordering shifts.
 *   FIFO     (1): index of first block large enough
 *   BESTFIT  (2): index of smallest block >= blocksize
 *   WORSTFIT (3): index of largest block >= blocksize
 * Returns index of chosen block, or -1 if none found.
 */
static int find_block_index(list_t *freelist, int blocksize, int policy)
{
    node_t *current  = freelist->head;
    int     idx      = 0;
    int     best_idx = -1;
    int     best_size = -1;

    while (current != NULL)
    {
        int cur_size = current->blk->end - current->blk->start + 1;

        if (cur_size >= blocksize)
        {
            if (policy == 1) /* FIFO: first fit, return immediately */
                return idx;

            if (policy == 2) /* BESTFIT: smallest sufficient block */
            {
                if (best_idx == -1 || cur_size < best_size)
                {
                    best_idx  = idx;
                    best_size = cur_size;
                }
            }
            else if (policy == 3) /* WORSTFIT: largest sufficient block */
            {
                if (best_idx == -1 || cur_size > best_size)
                {
                    best_idx  = idx;
                    best_size = cur_size;
                }
            }
        }

        current = current->next;
        idx++;
    }

    return best_idx;
}

/*
 * Allocates blocksize memory to process pid from the free list.
 * Uses find_block_index() to select the correct block per policy
 * at allocation time, independent of list order.
 * Any leftover fragment is returned to the free list via policy.
 */
void allocate_memory(list_t *freelist, list_t *alloclist,
                     int pid, int blocksize, int policy)
{
    int idx = find_block_index(freelist, blocksize, policy);

    if (idx == -1)
    {
        printf("Error: Not Enough Memory\n");
        return;
    }

    block_t *blk = list_remove_at_index(freelist, idx);
    if (blk == NULL)
    {
        printf("Error: Failed to remove block from free list\n");
        return;
    }

    /* Save original end before trimming block to requested size */
    int original_end = blk->end;

    blk->pid = pid;
    blk->end = blk->start + blocksize - 1;

    /* Insert into alloc list sorted by address */
    list_add_ascending_by_address(alloclist, blk);

    /* Return any leftover fragment to the free list */
    if (original_end > blk->end)
    {
        block_t *fragment = (block_t *)malloc(sizeof(block_t));
        if (fragment == NULL)
        {
            fprintf(stderr, "Error: malloc failed for fragment\n");
            exit(1);
        }
        fragment->pid   = 0;
        fragment->start = blk->end + 1;
        fragment->end   = original_end;

        add_to_free_list(freelist, fragment, policy);
    }
}

/*
 * Deallocates the memory block owned by process pid.
 * Removes from alloc list, resets pid to 0, and returns
 * block to the free list using the shared policy helper.
 */
void deallocate_memory(list_t *alloclist, list_t *freelist,
                       int pid, int policy)
{
    if (!list_is_in_by_pid(alloclist, pid))
    {
        printf("Error: Can't locate Memory Used by PID: %d\n", pid);
        return;
    }

    int      idx = list_get_index_of_by_Pid(alloclist, pid);
    block_t *blk = list_remove_at_index(alloclist, idx);

    if (blk == NULL)
    {
        printf("Error: Failed to remove block from alloc list\n");
        return;
    }

    blk->pid = 0;
    add_to_free_list(freelist, blk, policy);
}

/*
 * Coalesces the free list by sorting blocks by address first,
 * then merging all physically adjacent blocks into larger blocks.
 */
list_t *coalese_memory(list_t *list)
{
    list_t  *temp_list = list_alloc();
    block_t *blk;

    /* Sort free list by ascending address */
    while ((blk = list_remove_from_front(list)) != NULL)
        list_add_ascending_by_address(temp_list, blk);

    /* Merge physically adjacent blocks */
    list_coalese_nodes(temp_list);

    return temp_list;
}

void print_list(list_t *list, char *message)
{
    node_t  *current = list->head;
    block_t *blk;
    int      i = 0;

    printf("%s:\n", message);

    while (current != NULL)
    {
        blk = current->blk;
        printf("Block %d:\t START: %d\t END: %d", i, blk->start, blk->end);

        if (blk->pid != 0)
            printf("\t PID: %d\n", blk->pid);
        else
            printf("\n");

        current = current->next;
        i++;
    }
}

/* DO NOT MODIFY */
int main(int argc, char *argv[])
{
    int     PARTITION_SIZE, inputdata[200][2], N = 0, Memory_Mgt_Policy;
    list_t *FREE_LIST  = list_alloc();
    list_t *ALLOC_LIST = list_alloc();
    int     i;

    if (argc != 3)
    {
        printf("usage: ./mmu <input file> -{F | B | W}\n"
               "(F=FIFO | B=BESTFIT | W=WORSTFIT)\n");
        exit(1);
    }

    get_input(argv, inputdata, &N, &PARTITION_SIZE, &Memory_Mgt_Policy);

    /* Create and insert the initial memory partition */
    block_t *partition = malloc(sizeof(block_t));
    if (partition == NULL)
    {
        fprintf(stderr, "Error: malloc failed for initial partition\n");
        exit(1);
    }
    partition->pid   = 0;
    partition->start = 0;
    partition->end   = PARTITION_SIZE + partition->start - 1; /* original formula */

    list_add_to_front(FREE_LIST, partition);

    for (i = 0; i < N; i++)
    {
        printf("************************\n");

        if (inputdata[i][0] != -99999 && inputdata[i][0] > 0)
        {
            printf("ALLOCATE: %d FROM PID: %d\n",
                   inputdata[i][1], inputdata[i][0]);
            allocate_memory(FREE_LIST, ALLOC_LIST,
                            inputdata[i][0], inputdata[i][1],
                            Memory_Mgt_Policy);
        }
        else if (inputdata[i][0] != -99999 && inputdata[i][0] < 0)
        {
            printf("DEALLOCATE MEM: PID %d\n", abs(inputdata[i][0]));
            deallocate_memory(ALLOC_LIST, FREE_LIST,
                              abs(inputdata[i][0]), Memory_Mgt_Policy);
        }
        else
        {
            printf("COALESCE/COMPACT\n");
            FREE_LIST = coalese_memory(FREE_LIST);
        }

        printf("************************\n");
        print_list(FREE_LIST,  "Free Memory");
        print_list(ALLOC_LIST, "\nAllocated Memory");
        printf("\n\n");
    }

    list_free(FREE_LIST);
    list_free(ALLOC_LIST);

    return 0;
}