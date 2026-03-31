// list/list.c
//
// Implementation for linked list.
// Manages memory partition blocks for MMU simulation.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "list.h"

list_t *list_alloc()
{
    list_t *list = (list_t *)malloc(sizeof(list_t));
    list->head   = NULL;
    return list;
}

node_t *node_alloc(block_t *blk)
{
    node_t *node = malloc(sizeof(node_t));
    node->next   = NULL;
    node->blk    = blk;
    return node;
}

/* Free the entire list including all nodes and their blocks */
void list_free(list_t *l)
{
    node_t *current = l->head;
    node_t *next;

    while (current != NULL)
    {
        next = current->next;
        free(current->blk); /* free the memory block */
        free(current);      /* free the node itself  */
        current = next;
    }
    free(l);
}

void node_free(node_t *node)
{
    free(node);
}

void list_print(list_t *l)
{
    node_t  *current = l->head;
    block_t *b;

    if (current == NULL)
    {
        printf("list is empty\n");
        return;
    }
    while (current != NULL)
    {
        b = current->blk;
        printf("PID=%d START:%d END:%d", b->pid, b->start, b->end);
        current = current->next;
    }
}

int list_length(list_t *l)
{
    node_t *current = l->head;
    int     i       = 0;
    while (current != NULL)
    {
        i++;
        current = current->next;
    }
    return i;
}

void list_add_to_back(list_t *l, block_t *blk)
{
    node_t *newNode = node_alloc(blk);
    newNode->next   = NULL;

    if (l->head == NULL)
    {
        l->head = newNode;
    }
    else
    {
        node_t *current = l->head;
        while (current->next != NULL)
            current = current->next;
        current->next = newNode;
    }
}

void list_add_to_front(list_t *l, block_t *blk)
{
    node_t *newNode = node_alloc(blk);
    newNode->next   = l->head;
    l->head         = newNode;
}

/* Insert block at given index */
void list_add_at_index(list_t *l, block_t *blk, int index)
{
    int     i       = 0;
    node_t *newNode = node_alloc(blk);
    node_t *current = l->head;

    if (index == 0)
    {
        /* point to current head, not head->next */
        newNode->next = l->head;
        l->head       = newNode;
    }
    else if (index > 0)
    {
        while (i < index - 1 && current->next != NULL)
        {
            current = current->next;
            i++;
        }
        newNode->next = current->next;
        current->next = newNode;
    }
}

/* Insert block in ascending order by start address */
void list_add_ascending_by_address(list_t *l, block_t *newblk)
{
    node_t *newNode = node_alloc(newblk);
    node_t *current = l->head;
    node_t *prev    = NULL;

    /* Find insertion point where newblk->start is less than current */
    while (current != NULL && newblk->start > current->blk->start)
    {
        prev    = current;
        current = current->next;
    }

    newNode->next = current;
    if (prev == NULL)
        l->head    = newNode; /* insert at front */
    else
        prev->next = newNode;
}

/* Insert block in ascending order by block size (Best Fit - smallest first) */
void list_add_ascending_by_blocksize(list_t *l, block_t *newblk)
{
    node_t *newNode  = node_alloc(newblk);
    node_t *current  = l->head;
    node_t *prev     = NULL;
    int     new_size = newblk->end - newblk->start + 1; /* consistent size formula */

    /* Find insertion point where new_size is less than current block size */
    while (current != NULL &&
           new_size > (current->blk->end - current->blk->start + 1))
    {
        prev    = current;
        current = current->next;
    }

    newNode->next = current;
    if (prev == NULL)
        l->head    = newNode; /* insert at front */
    else
        prev->next = newNode;
}

/* Insert block in descending order by block size (Worst Fit - largest first) */
void list_add_descending_by_blocksize(list_t *l, block_t *blk)
{
    node_t *current;
    node_t *prev;
    node_t *newNode  = node_alloc(blk);

    /* Use end-start+1 consistently for block size calculation */
    int newblk_size  = blk->end - blk->start + 1;
    int curblk_size;

    if (l->head == NULL)
    {
        l->head = newNode;
    }
    else
    {
        prev        = current = l->head;
        curblk_size = current->blk->end - current->blk->start + 1;

        if (current->next == NULL) /* only one node in list */
        {
            if (newblk_size >= curblk_size)
            {
                newNode->next = l->head;
                l->head       = newNode;
            }
            else
            {
                current->next = newNode;
                newNode->next = NULL;
            }
        }
        else /* two or more nodes in list */
        {
            if (newblk_size >= curblk_size)
            {
                newNode->next = l->head;
                l->head       = newNode;
            }
            else
            {
                while (current != NULL && newblk_size <= curblk_size)
                {
                    prev    = current;
                    current = current->next;

                    /* keep size calculation consistent with end-start+1 */
                    if (current != NULL)
                        curblk_size = current->blk->end - current->blk->start + 1;
                }
                prev->next    = newNode;
                newNode->next = current;
            }
        }
    }
}

/* Merge physically adjacent free blocks in a sorted-by-address list */
void list_coalese_nodes(list_t *l)
{
    node_t *prev    = l->head;
    node_t *current;

    if (prev == NULL) return;

    current = prev->next;

    while (current != NULL)
    {
        if (prev->blk->end + 1 == current->blk->start)
        {
            /* Physically adjacent - extend prev block to cover current */
            prev->blk->end = current->blk->end;

            /* Remove current node from list and free it */
            prev->next = current->next;
            node_free(current);
            current = prev->next; /* check next candidate */
        }
        else
        {
            /* Not adjacent - advance both pointers */
            prev    = current;
            current = current->next;
        }
    }
}

block_t *list_remove_from_back(list_t *l)
{
    block_t *value   = NULL;
    node_t  *current = l->head;

    if (l->head == NULL)
        return value;

    if (current->next == NULL) /* single node */
    {
        value   = current->blk;
        l->head = NULL;
        node_free(current);
    }
    else
    {
        /* Traverse to second-to-last node */
        while (current->next->next != NULL)
            current = current->next;
        value         = current->next->blk;
        node_free(current->next);
        current->next = NULL;
    }
    return value;
}

block_t *list_get_from_front(list_t *l)
{
    if (l->head == NULL)
        return NULL;
    return l->head->blk;
}

block_t *list_remove_from_front(list_t *l)
{
    if (l->head == NULL)
        return NULL;

    node_t  *current = l->head;
    block_t *value   = current->blk; /* save block before freeing node */
    l->head          = l->head->next;
    node_free(current);
    return value;
}

block_t *list_remove_at_index(list_t *l, int index)
{
    int      i;
    block_t *value = NULL;
    bool     found = false;

    if (l->head == NULL)
        return value;
    if (index == 0)
        return list_remove_from_front(l);

    node_t *current = l->head;
    node_t *prev    = current;

    i = 0;
    while (current != NULL && !found)
    {
        if (i == index)
            found = true;
        else
        {
            prev    = current;
            current = current->next;
            i++;
        }
    }

    if (found)
    {
        value      = current->blk;
        prev->next = current->next;
        node_free(current);
    }
    return value;
}

bool compareBlks(block_t *a, block_t *b)
{
    return (a->pid == b->pid && a->start == b->start && a->end == b->end);
}

bool compareSize(int a, block_t *b)
{
    return (a <= (b->end - b->start) + 1);
}

bool comparePid(int a, block_t *b)
{
    return (a == b->pid);
}

bool list_is_in(list_t *l, block_t *value)
{
    node_t *current = l->head;
    while (current != NULL)
    {
        if (compareBlks(value, current->blk))
            return true;
        current = current->next;
    }
    return false;
}

bool list_is_in_by_size(list_t *l, int Size)
{
    node_t *current = l->head;
    while (current != NULL)
    {
        if (compareSize(Size, current->blk))
            return true;
        current = current->next;
    }
    return false;
}

/* Check if a block with matching pid exists in the list */
bool list_is_in_by_pid(list_t *l, int pid)
{
    node_t *current = l->head;
    while (current != NULL)
    {
        if (comparePid(pid, current->blk))
            return true;
        current = current->next;
    }
    return false;
}

block_t *list_get_elem_at(list_t *l, int index)
{
    int      i;
    block_t *value = NULL;

    if (l->head == NULL) return value;
    if (index == 0)      return list_get_from_front(l);

    node_t *current = l->head;
    i = 0;
    while (current != NULL)
    {
        if (i == index)
            return current->blk;
        current = current->next;
        i++;
    }
    return value;
}

int list_get_index_of(list_t *l, block_t *value)
{
    int     i       = 0;
    node_t *current = l->head;

    if (l->head == NULL) return -1;

    while (current != NULL)
    {
        if (compareBlks(value, current->blk))
            return i;
        current = current->next;
        i++;
    }
    return -1;
}

int list_get_index_of_by_Size(list_t *l, int Size)
{
    int     i       = 0;
    node_t *current = l->head;

    if (l->head == NULL) return -1;

    while (current != NULL)
    {
        if (compareSize(Size, current->blk))
            return i;
        current = current->next;
        i++;
    }
    return -1;
}

int list_get_index_of_by_Pid(list_t *l, int pid)
{
    int     i       = 0;
    node_t *current = l->head;

    if (l->head == NULL) return -1;

    while (current != NULL)
    {
        if (comparePid(pid, current->blk))
            return i;
        current = current->next;
        i++;
    }
    return -1;
}