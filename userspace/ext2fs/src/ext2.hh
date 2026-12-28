#pragma once

#include <pmos/endian.hh>
#include <cstdint>

using namespace pmos;

struct Ext2Superblock {
    le32 s_inodes_count;
    le32 s_blocks_count;
    le32 s_r_blocks_count;
    le32 s_free_blocks_count;
    le32 s_free_inodes_count;
    le32 s_first_data_block;
    le32 s_log_block_size;
    le32 s_log_frag_size;
    le32 s_blocks_per_group;
    le32 s_frags_per_group;
    le32 s_inodes_per_group;
    le32 s_mtime;
    le32 s_wtime;
    le16 s_mnt_count;
    le16 s_max_mnt_count;
    le16 s_magic;
    le16 s_state;
    le16 s_errors;
    le16 s_minor_rev_level;
    le32 s_lastcheck;
    le32 s_checkinterval;
    le32 s_creator_os;
    le32 s_rev_level;
    le16 s_def_resuid;
    le16 s_def_resgid;

    // -- EXT2_DYNAMIC_REV Specific --
    le32 s_first_ino;
    le16 s_inode_size;
    le16 s_block_group_nr;
    le32 s_feature_compat;
    le32 s_feature_incompat;
    le32 s_feature_ro_compat;
    uint8_t s_uuid[16];
    char s_volume_name[16];
    char s_last_mounted[64];
    le32 s_algo_bitmap;

    // -- Performance Hints --
    uint8_t s_prealloc_blocks;
    uint8_t s_prealloc_dir_blocks;
    le16 s_padding1;

    // -- Journaling Support --
    uint8_t s_journal_uuid[16];
    le32 s_journal_inum;
    le32 s_journal_dev;
    le32 s_last_orphan;

    // -- Directory Indexing Support --
    le32 s_hash_seed[4];
    uint8_t s_def_hash_version;
    uint8_t s_reserved_char_pad[3];

    // -- Other Options --
    le32 s_default_mount_options;
    le32 s_first_meta_bg;
    uint8_t s_reserved[760];
};
static_assert(sizeof(Ext2Superblock) == 1024);
