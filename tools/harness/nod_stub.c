/* Functional stub of the nod FFI for GameCube ISOs.
 *
 * Handles the stream-backed open path used by borealis::disc: a GCN ISO is a raw
 * image, so "logical size" is the stream length and sequential reads serve from it.
 * Not a replacement for nod (no recompression, no Wii crypto) — only the calls
 * borealis, the harness, and tools/disc_hash need are implemented.
 */
#define _POSIX_C_SOURCE 200809L /* fseeko/ftello */
#include <nod.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct NodHandle {
  struct NodDiscStream stream;
  int64_t len;
  uint64_t offset;
};

/* Path-based open support (used by tools/disc_hash): a plain FILE* fed through the
 * same stream machinery. */
struct StubFileStream {
  FILE *file;
  int64_t len;
};

static int64_t stub_file_read_at(void *user_data, uint64_t offset, void *out, size_t len) {
  struct StubFileStream *fs = (struct StubFileStream *)user_data;
  if (fseeko(fs->file, (off_t)offset, SEEK_SET) != 0) {
    return -1;
  }
  size_t got = fread(out, 1, len, fs->file);
  return (int64_t)got;
}

static int64_t stub_file_stream_len(void *user_data) {
  return ((struct StubFileStream *)user_data)->len;
}

static void stub_file_close(void *user_data) {
  struct StubFileStream *fs = (struct StubFileStream *)user_data;
  fclose(fs->file);
  free(fs);
}

static const char* g_last_error = "";

const char *nod_error_message(void) {
  return g_last_error;
}

void nod_free(struct NodHandle *handle) {
  if (handle == NULL) {
    return;
  }
  if (handle->stream.close != NULL) {
    handle->stream.close(handle->stream.user_data);
  }
  free(handle);
}

enum NodResult nod_disc_open(const char *path, const struct NodDiscOptions *options, struct NodHandle **out) {
  (void)options;
  if (path == NULL) {
    g_last_error = "missing path";
    *out = NULL;
    return NOD_RESULT_ERR_INVALID_HANDLE;
  }
  FILE *file = fopen(path, "rb");
  if (file == NULL) {
    g_last_error = "can't open disc image";
    *out = NULL;
    return NOD_RESULT_ERR_IO;
  }
  if (fseeko(file, 0, SEEK_END) != 0) {
    g_last_error = "can't seek disc image";
    fclose(file);
    *out = NULL;
    return NOD_RESULT_ERR_IO;
  }
  const off_t size = ftello(file);
  if (size < 0) {
    g_last_error = "can't measure disc image";
    fclose(file);
    *out = NULL;
    return NOD_RESULT_ERR_IO;
  }
  struct StubFileStream *fs = (struct StubFileStream *)calloc(1, sizeof(*fs));
  if (fs == NULL) {
    g_last_error = "out of memory";
    fclose(file);
    *out = NULL;
    return NOD_RESULT_ERR_OTHER;
  }
  fs->file = file;
  fs->len = (int64_t)size;
  struct NodDiscStream stream = {
    .user_data = fs,
    .read_at = stub_file_read_at,
    .stream_len = stub_file_stream_len,
    .close = stub_file_close,
  };
  return nod_disc_open_stream(&stream, NULL, out);
}

enum NodResult nod_disc_open_stream(const struct NodDiscStream *stream,
                                    const struct NodDiscOptions *options,
                                    struct NodHandle **out) {
  (void)options;
  if (stream == NULL || stream->read_at == NULL || stream->stream_len == NULL || stream->close == NULL) {
    g_last_error = "invalid NodDiscStream";
    *out = NULL;
    return NOD_RESULT_ERR_INVALID_HANDLE;
  }
  const int64_t len = stream->stream_len(stream->user_data);
  if (len < 0x440) {
    g_last_error = "disc image is too small";
    stream->close(stream->user_data);
    *out = NULL;
    return NOD_RESULT_ERR_FORMAT;
  }
  struct NodHandle *handle = (struct NodHandle *)calloc(1, sizeof(*handle));
  if (handle == NULL) {
    g_last_error = "out of memory";
    stream->close(stream->user_data);
    *out = NULL;
    return NOD_RESULT_ERR_OTHER;
  }
  handle->stream = *stream;  /* takes ownership of user_data */
  handle->len = len;
  handle->offset = 0;
  *out = handle;
  return NOD_RESULT_OK;
}

enum NodResult nod_disc_open_partition(struct NodHandle *disc, uint32_t index,
                                       const struct NodPartitionOptions *options,
                                       struct NodHandle **out) {
  (void)disc; (void)index; (void)options;
  g_last_error = "partitions are not implemented by the stub";
  *out = NULL;
  return NOD_RESULT_ERR_OTHER;
}

enum NodResult nod_disc_open_partition_kind(struct NodHandle *disc, uint32_t kind,
                                            const struct NodPartitionOptions *options,
                                            struct NodHandle **out) {
  (void)disc; (void)kind; (void)options;
  g_last_error = "partitions are not implemented by the stub";
  *out = NULL;
  return NOD_RESULT_ERR_OTHER;
}

enum NodResult nod_partition_open_file(struct NodHandle *partition, uint32_t fst_index,
                                       struct NodHandle **out) {
  (void)partition; (void)fst_index;
  g_last_error = "files are not implemented by the stub";
  *out = NULL;
  return NOD_RESULT_ERR_OTHER;
}

int64_t nod_read(struct NodHandle *handle, uint8_t *buf, size_t len) {
  if (handle == NULL || buf == NULL) {
    return -1;
  }
  if (handle->offset >= (uint64_t)handle->len) {
    return 0;
  }
  const uint64_t remaining = (uint64_t)handle->len - handle->offset;
  const size_t to_read = len < remaining ? len : (size_t)remaining;
  const int64_t read = handle->stream.read_at(handle->stream.user_data, handle->offset, buf, to_read);
  if (read < 0) {
    g_last_error = "stream read failed";
    return -1;
  }
  handle->offset += (uint64_t)read;
  return read;
}

int64_t nod_seek(struct NodHandle *handle, int64_t offset, int32_t whence) {
  if (handle == NULL) {
    return -1;
  }
  uint64_t base = 0;
  if (whence == 0) {
    base = 0;
  } else if (whence == 1) {
    base = handle->offset;
  } else if (whence == 2) {
    base = (uint64_t)handle->len;
  } else {
    return -1;
  }
  const int64_t target = (int64_t)base + offset;
  if (target < 0 || target > handle->len) {
    return -1;
  }
  handle->offset = (uint64_t)target;
  return (int64_t)handle->offset;
}

enum NodResult nod_disc_header(const struct NodHandle *disc, struct NodDiscHeader *out) {
  if (disc == NULL || out == NULL) {
    g_last_error = "invalid handle";
    return NOD_RESULT_ERR_INVALID_HANDLE;
  }
  uint8_t buf[0x440];
  const int64_t read = disc->stream.read_at(disc->stream.user_data, 0, buf, sizeof(buf));
  if (read < (int64_t)sizeof(buf)) {
    g_last_error = "failed to read disc header";
    return NOD_RESULT_ERR_IO;
  }
  memset(out, 0, sizeof(*out));
  memcpy(out->game_id, buf + 0x00, 6);
  out->disc_num = buf[0x06];
  out->disc_version = buf[0x07];
  out->audio_streaming = buf[0x08];
  out->audio_stream_buf_size = buf[0x09];
  memcpy(out->wii_magic, buf + 0x18, 4);
  memcpy(out->gcn_magic, buf + 0x1C, 4);
  memcpy(out->game_title, buf + 0x20, 64);
  return NOD_RESULT_OK;
}

uint64_t nod_disc_size(const struct NodHandle *disc) {
  return disc == NULL ? 0 : (uint64_t)disc->len;
}
