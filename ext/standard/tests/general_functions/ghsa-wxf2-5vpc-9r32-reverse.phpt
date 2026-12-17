--TEST--
GHSA-8w5p-3fr7-83xp (shell metacharacter after UTF-8 cannot use its escape as a GBK trail byte)
--SKIPIF--
<?php
if (substr(PHP_OS, 0, 3) == 'WIN') die('skip not for Windows');
if (!setlocale(LC_CTYPE, 'C.UTF-8', 'C.utf8')) die('skip C.UTF-8 locale not available');
if (!setlocale(LC_CTYPE, 'zh_CN.GBK', 'zh_CN.gbk')) die('skip zh_CN.GBK locale not available');
if (!is_executable('/bin/bash')) die('skip /bin/bash not available');
/* BSD libc accepts any GBK trail byte, so a GBK shell swallows the escape and fails closed */
if (escapeshellcmd("\x81\x7f") === "\x81\x7f") die('skip libc does not validate GBK trail bytes');
?>
--FILE--
<?php
require __DIR__ . '/ghsa-wxf2-5vpc-9r32.inc';

setlocale(LC_CTYPE, 'C.UTF-8', 'C.utf8');
/* U+4E01, UTF-8 e4 b8 81 */
$escaped = escapeshellcmd("a\xe4\xb8\x81|true");
echo bin2hex($escaped), "\n";

$locale = setlocale(LC_CTYPE, 'zh_CN.GBK', 'zh_CN.gbk');
setlocale(LC_CTYPE, 'C.UTF-8', 'C.utf8');
$res = ghsa_wxf2_bash('false ' . $escaped, $locale);
var_dump($res[1]);
?>
--EXPECT--
61e4b88127275c7c74727565
int(1)
