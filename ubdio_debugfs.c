// SPDX-License-Identifier: GPL-2.0
#include <linux/ubdio_debugfs.h>
#include <linux/module.h>
#include <linux/percpu.h>
#include <linux/preempt.h>
#include <linux/seq_file.h>
#include <linux/string.h>
#include <asm/local.h>

#include "ubdio_debugfs.h"

/*
 * Per-CPU I/O counters, same pattern as block layer disk_stats / part_stat:
 * Each field is indexed by UBDIO_IO_STATS_READ or UBDIO_IO_STATS_WRITE. Update
 * this CPU under preempt_disable() (io_inflight via local_t); readers sum
 * across CPUs.
 */
struct ubdio_io_stats {
	u64 io_issued[UBDIO_IO_STATS_NR];
	u64 io_bytes[UBDIO_IO_STATS_NR];
	local_t io_inflight[UBDIO_IO_STATS_NR];
	u64 io_failed[UBDIO_IO_STATS_NR];
	u64 io_issue_failed[UBDIO_IO_STATS_NR];
};

struct ubdio_io_stats_snapshot {
	u64 io_issued[UBDIO_IO_STATS_NR];
	u64 io_bytes[UBDIO_IO_STATS_NR];
	s64 io_inflight[UBDIO_IO_STATS_NR];
	u64 io_failed[UBDIO_IO_STATS_NR];
	u64 io_issue_failed[UBDIO_IO_STATS_NR];
};

static DEFINE_PER_CPU(struct ubdio_io_stats, ubdio_io_stats);
static struct dentry *ubdio_debugfs_root;
static const char * const ubdio_io_op_names[UBDIO_IO_STATS_NR] = {
	[UBDIO_IO_STATS_READ] = "read",
	[UBDIO_IO_STATS_WRITE] = "write",
};

static inline u32 ubdio_io_stats_index(u32 op)
{
	return !!op;
}

void ubdio_stats_io_issued(u32 op, u64 bytes)
{
	struct ubdio_io_stats *stats;
	u32 index = ubdio_io_stats_index(op);

	preempt_disable();
	stats = this_cpu_ptr(&ubdio_io_stats);
	stats->io_issued[index]++;
	stats->io_bytes[index] += bytes;
	local_inc(&stats->io_inflight[index]);
	preempt_enable();
}

void ubdio_stats_io_issue_failed(u32 op)
{
	struct ubdio_io_stats *stats;
	u32 index = ubdio_io_stats_index(op);

	preempt_disable();
	stats = this_cpu_ptr(&ubdio_io_stats);
	stats->io_issue_failed[index]++;
	preempt_enable();
}

void ubdio_stats_io_complete(u32 op, blk_status_t status)
{
	struct ubdio_io_stats *stats;
	u32 index = ubdio_io_stats_index(op);

	preempt_disable();
	stats = this_cpu_ptr(&ubdio_io_stats);
	if (status)
		stats->io_failed[index]++;
	local_dec(&stats->io_inflight[index]);
	preempt_enable();
}

static void ubdio_io_stats_snapshot(struct ubdio_io_stats_snapshot *out)
{
	unsigned int cpu;
	u32 index;

	memset(out, 0, sizeof(*out));
	for_each_possible_cpu(cpu) {
		struct ubdio_io_stats *s = per_cpu_ptr(&ubdio_io_stats, cpu);

		for (index = 0; index < UBDIO_IO_STATS_NR; index++) {
			out->io_issued[index] += s->io_issued[index];
			out->io_bytes[index] += s->io_bytes[index];
			out->io_inflight[index] += local_read(&s->io_inflight[index]);
			out->io_failed[index] += s->io_failed[index];
			out->io_issue_failed[index] += s->io_issue_failed[index];
		}
	}
}

static void ubdio_summary_show_op(struct seq_file *seq, u32 index,
				const struct ubdio_io_stats_snapshot *snapshot)
{
	const char *name = ubdio_io_op_names[index];

	seq_printf(seq, "%s_io_issued: %llu\n", name, snapshot->io_issued[index]);
	seq_printf(seq, "%s_io_bytes: %llu\n", name, snapshot->io_bytes[index]);
	seq_printf(seq, "%s_io_inflight: %lld\n", name, snapshot->io_inflight[index]);
	seq_printf(seq, "%s_io_failed: %llu\n", name, snapshot->io_failed[index]);
	seq_printf(seq, "%s_io_issue_failed: %llu\n", name, snapshot->io_issue_failed[index]);
}

static int ubdio_summary_show(struct seq_file *seq, void *unused)
{
	struct ubdio_io_stats_snapshot snapshot;
	u32 index;

	ubdio_io_stats_snapshot(&snapshot);

	for (index = 0; index < UBDIO_IO_STATS_NR; index++)
		ubdio_summary_show_op(seq, index, &snapshot);
	return 0;
}

static int ubdio_summary_open(struct inode *inode, struct file *file)
{
	return single_open(file, ubdio_summary_show, NULL);
}

static ssize_t ubdio_summary_write(struct file *file,
				 const char __user *buf, size_t count,
				 loff_t *ppos)
{
	unsigned int cpu;
	u32 index;

	if (!count)
		return 0;

	/* Reset cumulative counters only; leave io_inflight alone. */
	for_each_possible_cpu(cpu) {
		struct ubdio_io_stats *s = per_cpu_ptr(&ubdio_io_stats, cpu);

		for (index = 0; index < UBDIO_IO_STATS_NR; index++) {
			s->io_issued[index] = 0;
			s->io_bytes[index] = 0;
			s->io_failed[index] = 0;
			s->io_issue_failed[index] = 0;
		}
	}
	return count;
}

static const struct file_operations ubdio_summary_fops = {
	.owner = THIS_MODULE,
	.open = ubdio_summary_open,
	.read = seq_read,
	.write = ubdio_summary_write,
	.llseek = seq_lseek,
	.release = single_release,
};

static int ubdio_memory_open(struct inode *inode, struct file *file)
{
	return single_open(file, ubdio_debugfs_memory_show, NULL);
}

static const struct file_operations ubdio_memory_fops = {
	.owner = THIS_MODULE,
	.open = ubdio_memory_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

static int ubdio_topo_open(struct inode *inode, struct file *file)
{
	return single_open(file, ubdio_debugfs_topo_show, NULL);
}

static const struct file_operations ubdio_topo_fops = {
	.owner = THIS_MODULE,
	.open = ubdio_topo_open,
	.read = seq_read,
	.llseek = seq_lseek,
	.release = single_release,
};

void ubdio_debugfs_init(void)
{
	ubdio_debugfs_root = debugfs_create_dir("ubdio_device", NULL);
	debugfs_create_file("summary", 0600, ubdio_debugfs_root, NULL, &ubdio_summary_fops);
	debugfs_create_file("memory", 0400, ubdio_debugfs_root, NULL, &ubdio_memory_fops);
	debugfs_create_file("topo", 0400, ubdio_debugfs_root, NULL, &ubdio_topo_fops);
}

void ubdio_debugfs_exit(void)
{
	debugfs_remove_recursive(ubdio_debugfs_root);
	ubdio_debugfs_root = NULL;
}
