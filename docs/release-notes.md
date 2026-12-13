# Upcoming release notes

New features, improvements, bug fixes, and breaking changes to be included in the release notes.

## [rand](https://github.com/nalgeon/sqlean/blob/main/docs/rand.md)

The new `rand` extension generates random numbers: seedable pseudo-random sequences, values derived from a seed and a key, and cryptographically secure numbers from the operating system.

Pseudo-random numbers:

```text
rand_seed([seed1[, seed2]])
rand_int([lo, hi])
rand_float([lo, hi])
rand_norm([mean, stddev])
rand_exp([rate])
```

Keyed random numbers:

```text
rand_keyed_int(seed, key[, lo, hi])
rand_keyed_float(seed, key[, lo, hi])
```

Secure random numbers:

```text
rand_secure_int([lo, hi])
rand_secure_blob(n)
```

See the docs for details.
