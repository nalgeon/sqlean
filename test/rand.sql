-- Copyright (c) 2026 Anton Zhiyanov, MIT License
-- https://github.com/nalgeon/sqlean

.load dist/rand

-- The results are random, so the tests check their properties. Bounds on
-- counts are at least 5 standard deviations away from the expected value.

-- rand_secure_int
select '31_01', typeof(rand_secure_int()) = 'integer';
select '31_02', (select count(distinct rand_secure_int()) from generate_series(1, 1000)) = 1000;
-- the full 64-bit range: about half of the values are negative
select '31_03', (select count(*) from generate_series(1, 1000) where rand_secure_int() < 0) between 400 and 600;
-- not deterministic: each call gives a new value
select '31_04', rand_secure_int() <> rand_secure_int();
-- both ends of the range are included
select '31_05', typeof(rand_secure_int(1, 6)) = 'integer';
select '31_06', (select count(*) from generate_series(1, 1000) where rand_secure_int(1, 6) not between 1 and 6) = 0;
select '31_07', (select count(distinct rand_secure_int(1, 6)) from generate_series(1, 1000)) = 6;
select '31_08', (select count(distinct rand_secure_int(0, 1)) from generate_series(1, 1000)) = 2;
select '31_09', (select count(*) from generate_series(1, 1000) where rand_secure_int(-3, -1) not between -3 and -1) = 0;
select '31_10', rand_secure_int(5, 5) = 5;
-- every value is about equally likely: 1000 each, with a standard deviation of about 29
select '31_11', (
    select min(n) > 850 and max(n) < 1150 from (
        select count(*) as n from generate_series(1, 6000) group by rand_secure_int(1, 6)
    )
);
-- any range of 64-bit integers
select '31_12', typeof(rand_secure_int(-9223372036854775808, 9223372036854775807)) = 'integer';
select '31_13', rand_secure_int(-9223372036854775808, -9223372036854775808) = -9223372036854775808;
select '31_14', rand_secure_int(9223372036854775807, 9223372036854775807) = 9223372036854775807;
select '31_15', (select count(*) from generate_series(1, 1000) where rand_secure_int(0, 9223372036854775807) < 0) = 0;
select '31_16', (select count(*) from generate_series(1, 1000) where rand_secure_int(-9223372036854775808, -1) >= 0) = 0;
-- numeric text is converted
select '31_17', rand_secure_int('1', '6') between 1 and 6;
select '31_18', rand_secure_int(' 7 ', '7') = 7;
-- an empty range gives NULL
select '31_19', rand_secure_int(6, 1) is null;
select '31_20', rand_secure_int(9223372036854775807, -9223372036854775808) is null;
-- a bound that is not an integer gives NULL
select '31_21', rand_secure_int(1, 6.5) is null;
select '31_22', rand_secure_int(1.0, 6) is null;
select '31_23', rand_secure_int('a', 6) is null;
select '31_24', rand_secure_int(1, x'06') is null;
select '31_25', rand_secure_int(1, 1e100) is null;
-- NULL
select '31_26', rand_secure_int(null, 6) is null;
select '31_27', rand_secure_int(1, null) is null;
select '31_28', rand_secure_int(null, null) is null;

-- rand_secure_blob
select '32_01', typeof(rand_secure_blob(16)) = 'blob';
select '32_02', length(rand_secure_blob(16)) = 16;
select '32_03', length(rand_secure_blob(1)) = 1;
select '32_04', length(rand_secure_blob(1000000)) = 1000000;
select '32_05', (select count(distinct rand_secure_blob(16)) from generate_series(1, 1000)) = 1000;
select '32_06', rand_secure_blob(16) <> rand_secure_blob(16);
select '32_07', rand_secure_blob(16) <> zeroblob(16);
-- an empty blob for 0
select '32_08', typeof(rand_secure_blob(0)) = 'blob';
select '32_09', rand_secure_blob(0) = x'';
-- numeric text is converted
select '32_10', length(rand_secure_blob('16')) = 16;
-- a length that is negative or not an integer gives NULL
select '32_11', rand_secure_blob(-1) is null;
select '32_12', rand_secure_blob(-9223372036854775808) is null;
select '32_13', rand_secure_blob(1.5) is null;
select '32_14', rand_secure_blob(16.0) is null;
select '32_15', rand_secure_blob('abc') is null;
select '32_16', rand_secure_blob(x'10') is null;
-- NULL
select '32_17', rand_secure_blob(null) is null;
