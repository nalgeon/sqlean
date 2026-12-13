# rand: Random numbers in SQLite

The `sqlean-rand` extension generates random numbers: seedable pseudo-random sequences, values derived from a seed and a key, and cryptographically secure numbers from the operating system.

[Concepts](#concepts) •
[Pseudo-random numbers](#pseudo-random-numbers) •
[Keyed random numbers](#keyed-random-numbers) •
[Secure random numbers](#secure-random-numbers) •
[Acknowledgements](#acknowledgements) •
[Installation and usage](#installation-and-usage)

## Concepts

The extension has three kinds of random numbers. Pick one based on what you need:

| Kind                                            | Functions        | Reproducible             | Secure |
| ----------------------------------------------- | ---------------- | ------------------------ | ------ |
| [Pseudo-random](#pseudo-random-numbers)         | `rand_*`         | with a seed, see below   | no     |
| [Keyed](#keyed-random-numbers)                  | `rand_keyed_*`   | always                   | no     |
| [Secure](#secure-random-numbers)                | `rand_secure_*`  | never                    | yes    |

**Pseudo-random** functions draw from a PCG generator (PCG-DXSM, 128 bits of state). Each database connection has its own generator. It is seeded from SQLite's `randomness()` when the extension is loaded, so a new connection gets a new sequence. To start a known sequence, call [rand_seed](#rand_seed) instead. The generator is fast and its numbers are statistically good, but it is predictable: don't use it for passwords, tokens or keys.

A seed makes the sequence repeatable, but it doesn't guarantee the same query results. SQL doesn't define the order in which rows are processed, so the same seed can give each row a different value after adding an index or changing the query, or after the query planner simply changes its mind. If you need each row to always get the same value, use keyed functions instead.

**Keyed** functions derive a value from a seed and a key, such as a row ID, without any state. The same seed and key always give the same value, whatever the query plan, the connection or the platform. This makes them the right tool for a reproducible sample (`where rand_keyed_float(42, id) < 0.1`). Keyed functions are deterministic, so they can also be used in indexes and generated columns.

**Secure** functions read from the operating system's cryptographically secure generator: `getrandom` on Linux, `arc4random_buf` on macOS and BSDs, `BCryptGenRandom` on Windows. Use them for anything an attacker shouldn't be able to guess. They are slower than the pseudo-random ones.

> SQLite's built-in `random()` and `randomblob()` use a ChaCha20 generator seeded by the database's VFS. With the default VFS on Unix, the seed comes from `/dev/urandom`. On Windows, it comes from the time, process ID and similar values, which are not good entropy. How good it is depends on how the host application compiled SQLite, so the extension doesn't rely on it for secure numbers.

### Ranges

Integer ranges include both ends: `rand_int(1, 6)` returns `1`, `2`, `3`, `4`, `5` or `6`, like a die. Every value in the range is equally likely (there is no modulo bias). Any range of 64-bit integers is allowed, up to the full one.

Float ranges include the lower end and exclude the upper one: `rand_float()` returns a value from `0` up to, but not including, `1`. The result has 53 random bits, the full precision of a double.

### NULL and invalid input

If any argument is `NULL`, the result is `NULL` (except for `rand_seed`, see below). Functions that don't take any arguments never return `NULL`.

Like SQLite's own functions, the extension returns `NULL` for invalid data instead of raising an error, so one bad row doesn't abort the whole query:

- An integer bound that is not an integer: `rand_int(1, 6.5)` is `NULL`. Numeric text is converted, so `rand_int('1', '6')` works.
- A float bound or parameter that is infinite or not a number.
- An empty range: `rand_int(6, 1)` and `rand_float(1, 0)` are `NULL`.
- An out-of-range distribution parameter: a negative standard deviation for `rand_norm`, a non-positive rate for `rand_exp`, a negative length for `rand_secure_blob`.

A seed that is not an integer, including `NULL` and a float such as `42.0`, is an error (`rand_seed: seed must be an integer`), because silently not seeding the generator would make the results look reproducible when they aren't. Failing to read from the operating system's generator is also an error.

## Pseudo-random numbers

[rand_seed](#rand_seed) •
[rand_int](#rand_int) •
[rand_float](#rand_float) •
[rand_norm](#rand_norm) •
[rand_exp](#rand_exp)

### rand_seed

```text
rand_seed([seed1[, seed2]])
```

Reseeds the connection's generator, so the pseudo-random functions start a new sequence. Returns `NULL`.

`seed1` and `seed2` are 64-bit integers, and together make up the 128-bit seed. A missing `seed2` is `0`. Without arguments, reseeds from SQLite's `randomness()`, as a new connection does.

The seed only affects the connection that calls `rand_seed`. Since it changes the state of the connection, `rand_seed` can only be called directly in a query, not from a view, a trigger, a generated column or similar schema objects.

```sql
select rand_seed(42);
select rand_int(1, 6) from generate_series(1, 5);
-- 6
-- 6
-- 1
-- 1
-- 2

select rand_seed(42);
select rand_float();
-- 0.253350666779898
```

### rand_int

```text
rand_int([lo, hi])
```

Returns a pseudo-random integer from `lo` to `hi`, both included. Without arguments, returns any 64-bit integer, positive or negative, like SQLite's `random()`.

```sql
select rand_int(1, 6);
-- 4

select rand_int(-10, 10);
-- -3

select rand_int();
-- -2627820202447361633

select rand_int(6, 1);
-- NULL
```

To shuffle rows or pick random ones, sort by a random value:

```sql
select * from products order by rand_int() limit 3;
```

### rand_float

```text
rand_float([lo, hi])
```

Returns a pseudo-random float from `lo` (included) to `hi` (excluded). Without arguments, from `0` to `1`. If `lo` equals `hi`, returns `lo`.

```sql
select rand_float();
-- 0.54457734281186

select rand_float(10, 20);
-- 13.7741982913612
```

### rand_norm

```text
rand_norm([mean, stddev])
```

Returns a pseudo-random float from the normal (Gaussian) distribution with the given mean and standard deviation. Without arguments, the mean is `0` and the standard deviation is `1`. If `stddev` is `0`, returns `mean`.

```sql
select rand_seed(42);
select rand_norm(100, 15);
-- 89.4905591207547
```

### rand_exp

```text
rand_exp([rate])
```

Returns a pseudo-random float from the exponential distribution with the given rate (the inverse of the mean). Without arguments, the rate is `1`. `rate` must be positive.

Use it to simulate the time between independent events, such as requests to a server.

```sql
-- seconds until the next request, if there are 2 requests per second on average
select rand_exp(2);
-- 0.344975890031486
```

## Keyed random numbers

[rand_keyed_int](#rand_keyed_int) •
[rand_keyed_float](#rand_keyed_float)

Each keyed function takes a `seed` (a 64-bit integer) and a `key`. The key can be an integer, a float, text or a blob. Different types give different values even if they look alike, so `42`, `42.0` and `'42'` are different keys (numeric text is not converted). Text keys give the same values whatever the database encoding.

The values are stable: they will stay the same in future versions of the extension and on every platform. The key is hashed with SipHash-2-4, keyed with the seed and the key's type, and the hash seeds a PCG generator. So `rand_keyed_int(seed, key, lo, hi)` gives the same value as `rand_int(lo, hi)` right after `rand_seed(hash, 0)`.

### rand_keyed_int

```text
rand_keyed_int(seed, key[, lo, hi])
```

Returns an integer from `lo` to `hi` (both included), derived from `seed` and `key`. Without `lo` and `hi`, returns any 64-bit integer.

```sql
select rand_keyed_int(42, 'alice', 1, 6);
-- 3

select rand_keyed_int(42, 'alice');
-- 6298787924611072324
```

Assign each user to one of four test groups, so that a user always stays in the same group:

```sql
select id, rand_keyed_int(2026, id, 1, 4) as test_group from users;
```

### rand_keyed_float

```text
rand_keyed_float(seed, key[, lo, hi])
```

Returns a float from `lo` (included) to `hi` (excluded), derived from `seed` and `key`. Without `lo` and `hi`, from `0` to `1`.

```sql
select rand_keyed_float(42, 'alice');
-- 0.305938113411721

select rand_keyed_float(42, 'alice', -1, 1);
-- -0.388123773176559
```

Select a reproducible 10% sample of the rows (change the seed to get another sample):

```sql
select * from orders where rand_keyed_float(42, id) < 0.1;
```

## Secure random numbers

[rand_secure_int](#rand_secure_int) •
[rand_secure_blob](#rand_secure_blob)

### rand_secure_int

```text
rand_secure_int([lo, hi])
```

Returns a cryptographically secure random integer from `lo` to `hi`, both included. Without arguments, returns any 64-bit integer.

```sql
-- a 6-digit one-time code
select printf('%06d', rand_secure_int(0, 999999));
-- 042817
```

### rand_secure_blob

```text
rand_secure_blob(n)
```

Returns a blob of `n` cryptographically secure random bytes. If `n` is `0`, returns an empty blob. A blob longer than SQLite's maximum length is an error.

There is no separate function for random text. To get a text token, such as a session ID or an API key, encode a random blob, for example with `hex`:

```sql
-- a 128-bit token
select hex(rand_secure_blob(16));
-- 8F3A0C5E9B2D47E1A6C4F0B83D9E2A71
```

## Acknowledgements

The PCG generator, bounded integers and the normal and exponential distributions are ported from Go's [math/rand/v2](https://pkg.go.dev/math/rand/v2) package.

The keyed functions use [SipHash](https://github.com/veorq/SipHash) by Jean-Philippe Aumasson and Daniel J. Bernstein, ported from the [Go implementation](https://github.com/dchest/siphash) by Dmitry Chestnykh.

## Installation and usage

SQLite command-line interface:

```
sqlite> .load ./rand
sqlite> select rand_int(1, 6);
```

See [How to install an extension](install.md) for usage with IDE, Python, etc.

↓ [Download](https://github.com/nalgeon/sqlean/releases/latest) the extension.

⛱ [Explore](https://github.com/nalgeon/sqlean) other extensions.

★ [Subscribe](https://antonz.org/subscribe/) to stay on top of new features.
