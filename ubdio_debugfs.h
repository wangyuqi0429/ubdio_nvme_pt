/* SPDX-License-Identifier: GPL-2.0 */
#ifndef UBDIO_DEBUGFS_H_
#define UBDIO_DEBUGFS_H_

#include <linux/blk_types.h>
#include <linux/types.h>

#define UBDIO_IO_STATS_READ 0U
#define UBDIO_IO_STATS_WRITE 1U
#define UBDIO_IO_STATS_NR 2U

struct seq_file;

void ubdio_debugfs_init(void);
void ubdio_debugfs_exit(void);
int ubdio_debugfs_memory_show(struct seq_file *seq, void *unused);
int ubdio_debugfs_topo_show(struct seq_file *seq, void *unused);

void ubdio_stats_io_issued(u32 op, u64 bytes);
void ubdio_stats_io_issue_failed(u32 op);
void ubdio_stats_io_complete(u32 op, blk_status_t status);

#endif
