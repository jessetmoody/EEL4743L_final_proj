#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct {
    char riff[4];
    uint32_t chunk_size;
    char wave[4];
} WAVMainHeader;

typedef struct {
    uint16_t audio_format;
    uint16_t num_channels;
    uint32_t sample_rate;
    uint32_t byte_rate;
    uint16_t block_align;
    uint16_t bits_per_sample;
    uint32_t data_size;
} WAVFormat;

typedef struct {
    WAVMainHeader main;
    WAVFormat fmt;
} WAVHeader;


// ---------------------------------------------------------
// SAFE WAV READER (NO FREEZE, NO INFINITE LOOP)
// ---------------------------------------------------------
int16_t* read_wav(const char* filename, WAVHeader* header, size_t* num_samples) {

    FILE* f = fopen(filename, "rb");
    if (!f) { printf("Cannot open %s\n", filename); return NULL; }

    // Read RIFF header
    if (fread(&header->main, sizeof(WAVMainHeader), 1, f) != 1) {
        printf("Invalid WAV: cannot read RIFF header.\n");
        fclose(f);
        return NULL;
    }

    // Basic validation
    if (strncmp(header->main.riff, "RIFF", 4) != 0 ||
        strncmp(header->main.wave, "WAVE", 4) != 0) {
        printf("Invalid WAV: not RIFF/WAVE.\n");
        fclose(f);
        return NULL;
    }

    // We must find "fmt " and "data" chunks
    int found_fmt = 0;
    int found_data = 0;
    uint32_t data_chunk_size = 0;
    long data_offset = 0;

    while (!found_fmt || !found_data) {
        char chunk_id[4];
        uint32_t chunk_size;

        if (fread(chunk_id, 1, 4, f) != 4) break;    // EOF → stop
        if (fread(&chunk_size, 4, 1, f) != 1) break; // EOF → stop

        // Corruption check (prevents infinite loops)
        if (chunk_size > 200000000) {
            printf("Corrupt WAV: absurd chunk size.\n");
            fclose(f);
            return NULL;
        }

        // Found fmt chunk
        if (strncmp(chunk_id, "fmt ", 4) == 0) {
            found_fmt = 1;

            if (chunk_size < 16) {
                printf("Invalid fmt chunk.\n");
                fclose(f);
                return NULL;
            }

            fread(&header->fmt.audio_format, 16, 1, f);

            // Skip any extra fmt bytes
            if (chunk_size > 16)
                fseek(f, chunk_size - 16, SEEK_CUR);
        }
        // Found data chunk
        else if (strncmp(chunk_id, "data", 4) == 0) {
            found_data = 1;
            data_chunk_size = chunk_size;
            data_offset = ftell(f);

            fseek(f, chunk_size, SEEK_CUR);
        }
        else {
            // Skip unknown chunk
            fseek(f, chunk_size, SEEK_CUR);
        }

        if (feof(f))
            break;
    }

    if (!found_fmt || !found_data) {
        printf("Could not find fmt or data chunk.\n");
        fclose(f);
        return NULL;
    }

    // Read data chunk now
    header->fmt.data_size = data_chunk_size;
    *num_samples = data_chunk_size / (header->fmt.bits_per_sample / 8);

    fseek(f, data_offset, SEEK_SET);

    int16_t* samples = malloc(data_chunk_size);
    if (!samples) {
        fclose(f);
        return NULL;
    }

    fread(samples, header->fmt.bits_per_sample / 8, *num_samples, f);
    fclose(f);

    return samples;
}


// ---------------------------------------------------------
// OPTIONAL: Downmix stereo → mono
// ---------------------------------------------------------
int16_t* downmix_if_stereo(int16_t* samples, size_t* n, uint16_t channels) {

    if (channels != 2) return samples;

    size_t mono_n = *n / 2;
    int16_t* mono = malloc(mono_n * sizeof(int16_t));

    for (size_t i = 0; i < mono_n; i++) {
        int32_t L = samples[2*i];
        int32_t R = samples[2*i + 1];
        mono[i] = (L + R) / 2;
    }

    free(samples);
    *n = mono_n;
    return mono;
}


// ---------------------------------------------------------
// CORRELATION SIMILARITY
// ---------------------------------------------------------
double similarity(const int16_t* a, size_t na,
                  const int16_t* b, size_t nb) {

    size_t n = na < nb ? na : nb;
    if (n == 0) return 0;

    double sumAB = 0, sumA2 = 0, sumB2 = 0;

    for (size_t i = 0; i < n; i++) {
        double x = a[i];
        double y = b[i];

        sumAB += x * y;
        sumA2 += x * x;
        sumB2 += y * y;
    }

    double denom = sqrt(sumA2 * sumB2);
    if (denom == 0) return 0;

    return sumAB / denom;
}


// ---------------------------------------------------------
// MAIN
// ---------------------------------------------------------
int main() {
    char file1[256], file2[256];
    printf("Enter first WAV file: ");
    scanf("%255s", file1);
    printf("Enter second WAV file: ");
    scanf("%255s", file2);

    WAVHeader h1 = {0}, h2 = {0};
    size_t n1, n2;

    int16_t* s1 = read_wav(file1, &h1, &n1);
    int16_t* s2 = read_wav(file2, &h2, &n2);

    if (!s1 || !s2) {
        printf("Error reading WAV files.\n");
        return 1;
    }

    // Downmix if stereo
    s1 = downmix_if_stereo(s1, &n1, h1.fmt.num_channels);
    s2 = downmix_if_stereo(s2, &n2, h2.fmt.num_channels);

    double sim = similarity(s1, n1, s2, n2);

    printf("Similarity: %.2f%%\n", sim * 100.0);

    free(s1);
    free(s2);
    return 0;
}
