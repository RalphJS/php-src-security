--TEST--
GHSA-8w5p-3fr7-83xp (digit after UTF-8 cannot start a GB18030 character that takes shell syntax)
--SKIPIF--
<?php
if (substr(PHP_OS, 0, 3) == 'WIN') die('skip not for Windows');
if (!setlocale(LC_CTYPE, 'C.UTF-8', 'C.utf8')) die('skip C.UTF-8 locale not available');
if (!setlocale(LC_CTYPE, 'zh_CN.GB18030', 'zh_CN.gb18030')) die('skip zh_CN.GB18030 locale not available');
if (!is_executable('/bin/bash')) die('skip /bin/bash not available');
?>
--FILE--
<?php
require __DIR__ . '/ghsa-wxf2-5vpc-9r32.inc';

$locale = setlocale(LC_CTYPE, 'zh_CN.GB18030', 'zh_CN.gb18030');
setlocale(LC_CTYPE, 'C.UTF-8', 'C.utf8');

/* bash decodes the command in the locale set by LC_ALL */
function run($cmd, $locale)
{
    $res = ghsa_wxf2_bash($cmd, $locale);
    return $res[0];
}

/* U+4E01 (UTF-8 e4 b8 81), U+672C (e6 9c ac), U+529F (e5 8a 9f) */
$ding = "\xe4\xb8\x81";
$ben = "\xe6\x9c\xac";
$gong = "\xe5\x8a\x9f";

/* The backslash would be the third byte of a four byte character */
$escaped = escapeshellcmd("a{$ding}0&printf INJECTED");
echo $escaped, "\n", run("printf '[%s]' " . $escaped, $locale), "\n";

/* The closing quote would be the third byte of a four byte character */
$escaped = escapeshellarg("a{$ben}1") . ' ' . escapeshellarg(';printf INJECTED;');
echo $escaped, "\n", run("printf '[%s]' " . $escaped, $locale), "\n";

/* The space would be the third byte of a four byte character */
$escaped = escapeshellcmd("{$gong}9 *");
echo $escaped, "\n", run("printf '[%s]' " . $escaped, $locale), "\n";

/* The opening quote would be the third byte of a four byte character */
$escaped = escapeshellcmd("{$ben}0'x' y");
echo $escaped, "\n", run("printf '[%s]' " . $escaped, $locale), "\n";
?>
--EXPECT--
a丁''0\&printf INJECTED
[a丁0&printf][INJECTED]
'a本''1' ';printf INJECTED;'
[a本1][;printf INJECTED;]
功''9 \*
[功9][*]
本''0'x' y
[本0x][y]
