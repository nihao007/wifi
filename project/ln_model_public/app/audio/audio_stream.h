#ifndef __AUDIO_BUFFER_H
#define __AUDIO_BUFFER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <utils/list.h>
#include <audio/audio_def.h>
#include <common.h>

#ifndef CONFIG_AUDIO_STEAM_BUFFER_SIZE
    #define AS_BUFFER_SIZE      (1024 * 30)
#else
    #define AS_BUFFER_SIZE      (CONFIG_AUDIO_STEAM_BUFFER_SIZE)
#endif

//AUDIO_PLAY_BUFFER_DURATION = (30,720 * 1000) / (16,000 * 2)
                        //  = 30,720,000 / 32,000
                        //  = 960 毫秒
                        //  ≈ 0.96 秒
#define AUDIO_PLAY_BUFFER_DURATION ((AS_BUFFER_SIZE * 1000) / (AUDIO_SAMPLE_RATE * 2))

/**
 * @struct audio_info
 * @brief Audio format information structure
 * @details Contains all necessary audio format parameters for stream processing
 */
typedef struct audio_info
{
    audio_fmt_t     format;         /**< Audio format (MP3, OPUS, etc.) */
    uint16_t        sample_rate;    /**< Sample rate in Hz (e.g., 44100) */
    uint16_t        bit_rate;       /**< Bit rate in kbps (e.g., 128) */
    uint8_t         bit_depth;      /**< Bit depth in bits (e.g., 16) */
    uint8_t         channels;       /**< Number of audio channels (1=mono, 2=stereo) */
    uint32_t        is_stream  :  1;
    uint32_t        is_fin     :  1;
    uint32_t        frame_size : 10;
    uint32_t        frame_off  : 10;
    uint32_t                   : 10;
}
audio_info_t;

/**
 * @brief Initialize the audio stream buffer
 * @details Allocates and initializes the internal linear buffer for audio stream processing.
 *          Must be called before any other audio_stream_* functions.
 *
 * @return 0 on success, negative value on error
 *
 * @see audio_stream_deinit()
 */
int audio_stream_init(void);

/**
 * @brief Deinitialize the audio stream buffer
 * @details Releases all allocated resources and cleans up the audio stream buffer.
 *          After calling this function, no other audio_stream_* functions should be called
 *          until audio_stream_init() is called again.
 *
 * @return 0 on success, negative value on error
 *
 * @see audio_stream_init()
 */
int audio_stream_deinit(void);

/**
 * @brief Append new audio data to the stream buffer
 * @details Adds new audio data to the end of the stream buffer. If the buffer contains
 *          data with different audio format, the operation will fail. This function is
 *          typically used for the first packet or when starting a new audio stream.
 *
 * @param[in] info Audio format information for the data being appended
 * @param[in] data Pointer to the audio data to append
 * @param[in] size Size of the data in bytes
 *
 * @return 0 on success, negative value on error
 *
 * @note The data is copied into the internal buffer, so the caller retains ownership
 *       of the input data pointer.
 * @note This function may trigger buffer compaction if necessary.
 *
 * @warning Ensure that info parameters are valid for the audio format being used.
 *
 * @see audio_stream_extend_data()
 */
int audio_stream_append_data(audio_info_t info, const uint8_t *data, uint32_t size);

/**
 * @brief Extend existing audio data in the stream buffer
 * @details Appends audio data to the existing stream, assuming the format matches
 *          the current buffer content. This is more efficient than append_data as
 *          it skips format validation. Typically used for subsequent packets of
 *          the same audio stream.
 *
 * @param[in] info Audio format information (should match existing data)
 * @param[in] data Pointer to the audio data to extend
 * @param[in] size Size of the data in bytes
 *
 * @return 0 on success, negative value on error
 *
 * @note This function assumes format compatibility and is faster than append_data.
 * @note The data is copied into the internal buffer.
 *
 * @see audio_stream_append_data()
 */
int audio_stream_extend_data(audio_info_t info, const uint8_t *data, uint32_t size);

/**
 * @brief Peek at data in the stream buffer without consuming it
 * @details Returns a pointer to the beginning of the available data in the buffer
 *          for reading/decoding purposes. The data remains in the buffer until
 *          explicitly consumed using audio_stream_consume_data().
 *
 * @param[in] size_required Minimum number of bytes required. If less data is available,
 *                 NULL may be returned.
 * @param[out] info Info of curr stream context.
 * @param[out] size_ctx The actual number of bytes obtainable from the stream.
 *
 * @return Pointer to the data buffer on success, NULL on error or insufficient data
 * @retval non-NULL Valid pointer to at least 'size' bytes of continuous data
 * @retval NULL Buffer not initialized, empty, or insufficient data available
 *
 * @note The returned pointer is valid until the next call to any audio_stream_* function
 *       that modifies the buffer (append_data, extend_data, consume_data, clear).
 * @note The actual available data may be larger than the requested size.
 * @note This function enables zero-copy audio decoding.
 *
 * @warning Do not modify the data pointed to by the returned pointer.
 * @warning Do not store the returned pointer for later use as it may become invalid.
 *
 * @see audio_stream_consume_data()
 */
uint8_t *audio_stream_peek(uint32_t size_required, audio_info_t *info, uint32_t *size_ctx);

/**
 * @brief Consume (remove) data from the beginning of the stream buffer
 * @details Marks the specified amount of data as consumed, effectively removing it
 *          from the beginning of the buffer. This is typically called after
 *          successfully decoding audio data obtained via audio_stream_peek().
 *
 * @param[in] size Number of bytes to consume from the buffer
 *
 * @return 0 on success, negative value on error
 *
 * @note This function may trigger buffer compaction to maintain efficiency.
 * @note After consumption, previously obtained pointers from audio_stream_peek() become invalid.
 *
 * @see audio_stream_peek()
 */
int audio_stream_consume_data(uint32_t size);

/**
 * @brief Clear all data from the stream buffer
 * @details Removes all audio data from the buffer, resetting it to an empty state.
 *          This is useful when switching to a new audio stream or recovering from errors.
 *
 * @return 0 on success, negative value on error
 *
 * @note This operation is very fast as it only resets internal pointers.
 * @note All previously obtained pointers from audio_stream_peek() become invalid.
 */
int audio_stream_clear(void);

/**
 * @brief Check if the stream buffer is empty
 * @details Determines whether the buffer contains any audio data available for processing.
 *
 * @return 1 if empty, 0 if contains data
 *
 * @note This function is useful for flow control and determining when to feed more data.
 */
int audio_stream_is_empty(void);

uint32_t audio_stream_space_len(void);

/**
 * @brief Show the info of total audio buffer
 * @details Traverse the total context list and print the detail of each object
 */
void audio_stream_show(void);

#ifdef __cplusplus
}
#endif

#endif /* __AUDIO_BUFFER_H */
