-- Copyright (c) 2026 Anton Zhiyanov, MIT License
-- https://github.com/nalgeon/sqlean

.load dist/rand

-- The results are random, so the tests check their properties. Bounds on
-- counts are at least 5 standard deviations away from the expected value.

-- rand_seed
select '11_01', rand_seed(42) is null;
select '11_02', (select group_concat(rand_int(1, 6), ' ') from generate_series(1, 5)) = '6 6 1 1 2';
select '11_03', rand_seed(42) is null;
select '11_04', printf('%.15g', rand_float()) = '0.253350666779898';
select '11_05', printf('%.15g', rand_float()) = '0.54457734281186';
select '11_06', rand_seed(42, 0) is null;
select '11_07', rand_int() = -2627820202447361633;
-- seed2 is a part of the seed
select '11_08', rand_seed(42, 1) is null;
select '11_09', rand_int() <> -2627820202447361633;
-- the full 64-bit range of seeds
select '11_10', rand_seed(-1, -9223372036854775808) is null;
select '11_11', rand_int() = 4198039676004563429;
-- numeric text is converted
select '11_12', rand_seed('42') is null;
select '11_13', rand_int() = -2627820202447361633;
-- without arguments, starts a new sequence
select '11_14', rand_seed() is null;
select '11_15', rand_int() <> -2627820202447361633;
-- the same seed gives the same sequence
select '11_16', rand_seed(7) is null;
create temp table seq7 as select value as i, rand_int() as n from generate_series(1, 100);
select '11_17', rand_seed(7) is null;
select '11_18', (select count(*) from seq7 where n = rand_int()) = 100;
drop table seq7;

-- rand_int
select '12_01', typeof(rand_int()) = 'integer';
select '12_02', (select count(distinct rand_int()) from generate_series(1, 1000)) = 1000;
-- the full 64-bit range: about half of the values are negative
select '12_03', (select count(*) from generate_series(1, 1000) where rand_int() < 0) between 400 and 600;
select '12_04', rand_int() <> rand_int();
-- both ends of the range are included
select '12_05', typeof(rand_int(1, 6)) = 'integer';
select '12_06', (select count(*) from generate_series(1, 1000) where rand_int(1, 6) not between 1 and 6) = 0;
select '12_07', (select count(distinct rand_int(1, 6)) from generate_series(1, 1000)) = 6;
select '12_08', (select count(distinct rand_int(0, 1)) from generate_series(1, 1000)) = 2;
select '12_09', (select count(*) from generate_series(1, 1000) where rand_int(-10, 10) not between -10 and 10) = 0;
select '12_10', rand_int(5, 5) = 5;
select '12_11', rand_int(-9223372036854775808, -9223372036854775808) = -9223372036854775808;
select '12_12', rand_int(9223372036854775807, 9223372036854775807) = 9223372036854775807;
-- the full range
select '12_13', typeof(rand_int(-9223372036854775808, 9223372036854775807)) = 'integer';
select '12_14', (select count(*) from generate_series(1, 1000) where rand_int(-9223372036854775808, 9223372036854775807) < 0) between 400 and 600;
-- ranges near the limits
select '12_15', (select count(*) from generate_series(1, 1000) where rand_int(9223372036854775806, 9223372036854775807) not between 9223372036854775806 and 9223372036854775807) = 0;
select '12_16', (select count(*) from generate_series(1, 1000) where rand_int(-9223372036854775808, -9223372036854775807) not between -9223372036854775808 and -9223372036854775807) = 0;
-- uniform: each of 6 values is drawn about 1000 times out of 6000 (sd 29)
select '12_17', (select min(c) > 850 and max(c) < 1150 from (select count(*) as c from generate_series(1, 6000) group by rand_int(1, 6)));
-- numeric text is converted
select '12_18', rand_int('1', '1') = 1;
select '12_19', rand_int(' 3 ', '3') = 3;
-- nulls
select '12_20', rand_int(null, 6) is null;
select '12_21', rand_int(1, null) is null;
-- bad data
select '12_22', rand_int(6, 1) is null;
select '12_23', rand_int(1, 6.5) is null;
select '12_24', rand_int(1.5, 6) is null;
select '12_25', rand_int(1, 6.0) is null;
select '12_26', rand_int('a', 6) is null;
select '12_27', rand_int(1, x'06') is null;
select '12_28', rand_int(1, 1e100) is null;

-- rand_float
select '13_01', typeof(rand_float()) = 'real';
select '13_02', (select count(*) from generate_series(1, 1000) where rand_float() not between 0 and 1 or rand_float() = 1) = 0;
select '13_03', (select count(distinct rand_float()) from generate_series(1, 1000)) = 1000;
-- the mean of 1000 values is 0.5 (sd 0.009)
select '13_04', (select avg(rand_float()) from generate_series(1, 1000)) between 0.45 and 0.55;
select '13_05', typeof(rand_float(10, 20)) = 'real';
select '13_06', (select count(*) from generate_series(1, 1000) where rand_float(10, 20) < 10 or rand_float(10, 20) >= 20) = 0;
select '13_07', (select avg(rand_float(10, 20)) from generate_series(1, 1000)) between 14.5 and 15.5;
select '13_08', (select count(*) from generate_series(1, 1000) where rand_float(-1, 1) < -1 or rand_float(-1, 1) >= 1) = 0;
select '13_09', (select count(*) from generate_series(1, 1000) where rand_float(-1, 1) < 0) between 400 and 600;
-- integers are accepted
select '13_10', typeof(rand_float(1, 2)) = 'real';
select '13_11', (select count(*) from generate_series(1, 1000) where rand_float(1, 2) < 1 or rand_float(1, 2) >= 2) = 0;
-- lo = hi gives lo
select '13_12', rand_float(5, 5) = 5.0;
select '13_13', typeof(rand_float(5, 5)) = 'real';
-- a span that overflows
select '13_14', (select count(*) from generate_series(1, 1000) where rand_float(-1.7e308, 1.7e308) not between -1.7e308 and 1.7e308) = 0;
select '13_15', (select count(*) from generate_series(1, 1000) where rand_float(-1.7e308, 1.7e308) < 0) between 400 and 600;
-- a range narrower than the precision
select '13_16', rand_float(1, 1.0000000000000002) = 1.0;
-- numeric text is converted
select '13_17', rand_float('5', '5') = 5.0;
select '13_18', rand_float('2.5', '2.5') = 2.5;
-- nulls
select '13_19', rand_float(null, 1) is null;
select '13_20', rand_float(0, null) is null;
-- bad data
select '13_21', rand_float(1, 0) is null;
select '13_22', rand_float('a', 1) is null;
select '13_23', rand_float(0, x'01') is null;
select '13_24', rand_float(0, 1e999) is null;
select '13_25', rand_float(-1e999, 0) is null;
-- the seeded sequence
select '13_26', rand_seed(42) is null;
select '13_27', rand_float(10, 20) = 10 + 10 * 0.25335066677989804;

-- rand_norm
select '14_01', typeof(rand_norm()) = 'real';
select '14_02', (select count(distinct rand_norm()) from generate_series(1, 1000)) = 1000;
-- 10000 values: mean 0 (sd 0.01), variance 1 (sd 0.014)
create temp table norm as select rand_norm() as x from generate_series(1, 10000);
select '14_03', (select avg(x) from norm) between -0.05 and 0.05;
select '14_04', (select avg(x * x) - avg(x) * avg(x) from norm) between 0.93 and 1.07;
-- about 68% within 1 sd (sd 0.5%) and 95% within 2 sd
select '14_05', (select count(*) from norm where abs(x) < 1) between 6570 and 7080;
select '14_06', (select count(*) from norm where abs(x) < 2) between 9440 and 9660;
drop table norm;
-- mean and standard deviation
create temp table norm as select rand_norm(100, 15) as x from generate_series(1, 10000);
select '14_07', (select avg(x) from norm) between 99.25 and 100.75;
select '14_08', (select avg(x * x) - avg(x) * avg(x) from norm) between 207.36 and 243.36;
drop table norm;
select '14_09', typeof(rand_norm(1, 2)) = 'real';
select '14_10', rand_norm(-3, 0.0) = -3.0;
select '14_11', rand_norm(5, 0) = 5.0;
select '14_12', typeof(rand_norm(5, 0)) = 'real';
select '14_13', rand_norm('5', '0') = 5.0;
-- nulls
select '14_14', rand_norm(null, 1) is null;
select '14_15', rand_norm(0, null) is null;
-- bad data
select '14_16', rand_norm(0, -1) is null;
select '14_17', rand_norm('a', 1) is null;
select '14_18', rand_norm(0, x'01') is null;
select '14_19', rand_norm(1e999, 1) is null;
select '14_20', rand_norm(0, 1e999) is null;
-- the result overflows for about 29% of the values
select '14_21', (select count(*) from generate_series(1, 100) where rand_norm(0, 1.7e308) is null) between 5 and 55;
-- the seeded sequence
select '14_22', rand_seed(42) is null;
select '14_23', printf('%.15g', rand_norm(100, 15)) = '89.4905591207547';

-- rand_exp
select '15_01', typeof(rand_exp()) = 'real';
select '15_02', (select count(*) from generate_series(1, 1000) where rand_exp() < 0) = 0;
select '15_03', (select count(distinct rand_exp()) from generate_series(1, 1000)) = 1000;
-- 10000 values: mean 1 (sd 0.01), variance 1 (sd 0.03)
create temp table expo as select rand_exp() as x from generate_series(1, 10000);
select '15_04', (select avg(x) from expo) between 0.95 and 1.05;
select '15_05', (select avg(x * x) - avg(x) * avg(x) from expo) between 0.85 and 1.15;
-- about 63% below the mean (sd 0.5%)
select '15_06', (select count(*) from expo where x < 1) between 6070 and 6570;
drop table expo;
-- the mean is 1 / rate
select '15_07', (select avg(rand_exp(4)) from generate_series(1, 10000)) between 0.2375 and 0.2625;
select '15_08', (select avg(rand_exp(0.5)) from generate_series(1, 10000)) between 1.9 and 2.1;
select '15_09', typeof(rand_exp(2)) = 'real';
select '15_10', typeof(rand_exp('2')) = 'real';
-- nulls
select '15_11', rand_exp(null) is null;
-- bad data
select '15_12', rand_exp(0) is null;
select '15_13', rand_exp(-1) is null;
select '15_14', rand_exp('a') is null;
select '15_15', rand_exp(x'01') is null;
select '15_16', rand_exp(1e999) is null;
-- the result overflows
select '15_17', (select count(*) from generate_series(1, 100) where rand_exp(1e-308) is null) > 0;
-- the seeded sequence
select '15_18', rand_seed(42) is null;
select '15_19', printf('%.15g', rand_exp(0.5)) = '2.57380344535687';

-- rand_keyed_int
-- golden values: they must never change
select '21_01', rand_keyed_int(42, 'alice') = 6298787924611072324;
select '21_02', rand_keyed_int(42, 'alice', 1, 6) = 3;
select '21_03', rand_keyed_int(42, 'bob', 1, 6) = 6;
select '21_04', rand_keyed_int(42, 42) = -5435919907919555664;
select '21_05', rand_keyed_int(42, 42.0) = -4059332202829530705;
select '21_06', rand_keyed_int(42, '42') = -1032543663616031813;
select '21_07', rand_keyed_int(42, x'3432') = 5128198622905873138;
select '21_08', rand_keyed_int(42, '') = -2680592827559421948;
select '21_09', rand_keyed_int(42, x'') = -8582679004155679425;
select '21_10', rand_keyed_int(42, 0.0) = -7528268590655246410;
select '21_11', rand_keyed_int(42, -0.0) = -7528268590655246410;
select '21_12', rand_keyed_int(42, 1.5) = 9164788196161662914;
select '21_13', rand_keyed_int(42, 'привет') = 6308779580875092306;
select '21_14', rand_keyed_int(-1, -9223372036854775808) = 1459437082169027247;
select '21_15', rand_keyed_int(-9223372036854775808, 9223372036854775807) = 1534626738053231939;
select '21_16', rand_keyed_int(0, 0) = -9212122465100656841;
select '21_17', rand_keyed_int(2026, 1, 1, 4) = 4;
select '21_18', rand_keyed_int(7, 100, -10, 10) = 3;
select '21_19', rand_keyed_int(7, 100, -9223372036854775808, 9223372036854775807) = 2946987189506695974;
-- the same seed and key give the same value
select '21_20', rand_keyed_int(42, 'alice', 1, 6) = rand_keyed_int(42, 'alice', 1, 6);
select '21_21', (select count(distinct rand_keyed_int(42, 'alice')) from generate_series(1, 100)) = 1;
-- different keys and seeds give different values
select '21_22', (select count(distinct rand_keyed_int(42, value)) from generate_series(1, 1000)) = 1000;
select '21_23', (select count(distinct rand_keyed_int(value, 42)) from generate_series(1, 1000)) = 1000;
-- the range: four groups of about 2500 out of 10000 (sd 43)
select '21_24', (select count(*) from generate_series(1, 10000) where rand_keyed_int(2026, value, 1, 4) not between 1 and 4) = 0;
select '21_25', (select group_concat(c, ' ') from (select count(*) as c from generate_series(1, 10000) group by rand_keyed_int(2026, value, 1, 4))) = '2545 2527 2395 2533';
select '21_26', rand_keyed_int(42, 'alice', 5, 5) = 5;
select '21_27', typeof(rand_keyed_int(42, 'alice')) = 'integer';
-- the seed and bounds convert numeric text, the key doesn't
select '21_28', rand_keyed_int('42', 'alice') = 6298787924611072324;
select '21_29', rand_keyed_int(42, 'alice', '1', '6') = 3;
-- nulls
select '21_30', rand_keyed_int(null, 'alice') is null;
select '21_31', rand_keyed_int(42, null) is null;
select '21_32', rand_keyed_int(42, 'alice', null, 6) is null;
select '21_33', rand_keyed_int(42, 'alice', 1, null) is null;
-- bad data
select '21_34', rand_keyed_int(42.5, 'alice') is null;
select '21_35', rand_keyed_int('a', 'alice') is null;
select '21_36', rand_keyed_int(x'2a', 'alice') is null;
select '21_37', rand_keyed_int(42, 'alice', 6, 1) is null;
select '21_38', rand_keyed_int(42, 'alice', 1, 6.5) is null;
-- deterministic: works in indexes and generated columns
create table users(id integer primary key, name text, grp integer as (rand_keyed_int(2026, id, 1, 4)));
insert into users(id, name) select value, 'user' || value from generate_series(1, 100);
create index users_bucket on users(rand_keyed_int(7, name, 1, 10));
select '21_39', (select grp from users where id = 1) = 4;
select '21_40', (select count(*) from users where grp = rand_keyed_int(2026, id, 1, 4)) = 100;
select '21_41', (select count(*) from users where rand_keyed_int(7, name, 1, 10) = 3) = (select count(*) from users where +rand_keyed_int(7, name, 1, 10) = 3);
drop table users;

-- rand_keyed_float
-- golden values: they must never change
select '22_01', rand_keyed_float(42, 1) = 0.65628271463109344;
select '22_02', rand_keyed_float(42, 1, 10, 20) = 16.562827146310934;
select '22_03', rand_keyed_float(42, 'alice') = 0.30593811341172072;
select '22_04', rand_keyed_float(42, 'alice', -1, 1) = -0.38812377317655855;
-- a reproducible 10% sample
select '22_05', (select count(*) || ' ' || sum(value) from generate_series(1, 10000) where rand_keyed_float(42, value) < 0.1) = '1004 4913159';
select '22_06', typeof(rand_keyed_float(42, 'alice')) = 'real';
select '22_07', (select count(*) from generate_series(1, 1000) where rand_keyed_float(42, value) < 0 or rand_keyed_float(42, value) >= 1) = 0;
select '22_08', (select count(*) from generate_series(1, 1000) where rand_keyed_float(42, value, 10, 20) < 10 or rand_keyed_float(42, value, 10, 20) >= 20) = 0;
select '22_09', (select avg(rand_keyed_float(42, value)) from generate_series(1, 10000)) between 0.485 and 0.515;
-- the same seed and key give the same value
select '22_10', rand_keyed_float(42, 'alice') = rand_keyed_float(42, 'alice');
select '22_11', rand_keyed_float(42, 'alice', 5, 5) = 5.0;
select '22_12', rand_keyed_float(42, 'alice', -1.7e308, 1.7e308) between -1.7e308 and 1.7e308;
-- nulls
select '22_13', rand_keyed_float(null, 'alice') is null;
select '22_14', rand_keyed_float(42, null) is null;
select '22_15', rand_keyed_float(42, 'alice', null, 1) is null;
select '22_16', rand_keyed_float(42, 'alice', 0, null) is null;
-- bad data
select '22_17', rand_keyed_float(42.5, 'alice') is null;
select '22_18', rand_keyed_float(42, 'alice', 1, 0) is null;
select '22_19', rand_keyed_float(42, 'alice', 0, 1e999) is null;
select '22_20', rand_keyed_float(42, 'alice', 'a', 1) is null;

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
