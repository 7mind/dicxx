// SHA-256 as FIPS 180-4 defines it: what the replay needs to name a file by its digest.
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace gore {

namespace detail {

inline constexpr std::size_t sha256_block_bytes = 64;
inline constexpr std::size_t sha256_state_words = 8;
inline constexpr std::size_t sha256_length_bytes = 8;
inline constexpr std::size_t sha256_word_bytes = 4;
inline constexpr std::size_t sha256_block_words = sha256_block_bytes / sha256_word_bytes;
inline constexpr unsigned bits_per_byte = 8;
inline constexpr unsigned char sha256_padding_start = 0x80;

using Sha256State = std::array<std::uint32_t, sha256_state_words>;
using Sha256Block = std::array<unsigned char, sha256_block_bytes>;

inline constexpr Sha256State sha256_initial_state{
    0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
};

inline constexpr std::array<std::uint32_t, 64> sha256_round_constants{
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

// sha256_compress mixes one block into the state. The rotations and shifts are those of the standard.
constexpr void sha256_compress(Sha256State& state, const Sha256Block& block) {
    std::array<std::uint32_t, 64> w{};
    for (std::size_t i = 0; i < sha256_block_words; ++i) {
        for (std::size_t byte = 0; byte < sha256_word_bytes; ++byte) {
            w[i] = (w[i] << bits_per_byte) | block[i * sha256_word_bytes + byte];
        }
    }
    for (std::size_t i = sha256_block_words; i < w.size(); ++i) {
        std::uint32_t s0 = std::rotr(w[i - 15], 7) ^ std::rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        std::uint32_t s1 = std::rotr(w[i - 2], 17) ^ std::rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    Sha256State v = state;
    for (std::size_t i = 0; i < w.size(); ++i) {
        std::uint32_t s1 = std::rotr(v[4], 6) ^ std::rotr(v[4], 11) ^ std::rotr(v[4], 25);
        std::uint32_t choice = (v[4] & v[5]) ^ (~v[4] & v[6]);
        std::uint32_t t1 = v[7] + s1 + choice + sha256_round_constants[i] + w[i];
        std::uint32_t s0 = std::rotr(v[0], 2) ^ std::rotr(v[0], 13) ^ std::rotr(v[0], 22);
        std::uint32_t majority = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
        std::uint32_t t2 = s0 + majority;
        v = {t1 + t2, v[0], v[1], v[2], v[3] + t1, v[4], v[5], v[6]};
    }
    for (std::size_t i = 0; i < state.size(); ++i) {
        state[i] += v[i];
    }
}

}  // namespace detail

// sha256_hex returns the SHA-256 digest of a message as hexadecimal digits in lower case.
constexpr std::string sha256_hex(std::string_view message) {
    using namespace detail;
    Sha256State state = sha256_initial_state;
    Sha256Block block{};
    std::size_t filled = 0;
    auto add = [&](unsigned char byte) {
        block[filled++] = byte;
        if (filled == block.size()) {
            sha256_compress(state, block);
            filled = 0;
        }
    };
    for (char c : message) {
        add(static_cast<unsigned char>(c));
    }
    // the padding: one set bit, zeros up to the place of the length, the length in bits
    add(sha256_padding_start);
    while (filled != block.size() - sha256_length_bytes) {
        add(0);
    }
    const std::uint64_t bits = static_cast<std::uint64_t>(message.size()) * bits_per_byte;
    for (std::size_t byte = sha256_length_bytes; byte-- > 0;) {
        add(static_cast<unsigned char>(bits >> (byte * bits_per_byte)));
    }

    constexpr std::string_view digits = "0123456789abcdef";
    constexpr unsigned bits_per_digit = 4;
    std::string out;
    for (std::uint32_t word : state) {
        for (unsigned shift = sha256_word_bytes * bits_per_byte; shift != 0;) {
            shift -= bits_per_digit;
            out.push_back(digits[(word >> shift) % digits.size()]);
        }
    }
    return out;
}

// The examples of the standard: the empty message, one block, two blocks.
static_assert(sha256_hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
static_assert(sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
static_assert(sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
              "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

}  // namespace gore
