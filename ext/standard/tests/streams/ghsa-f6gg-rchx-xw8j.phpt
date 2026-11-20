--TEST--
GHSA-f6gg-rchx-xw8j: mixed-case FTPS URLs must enable TLS
--SKIPIF--
<?php
if (!extension_loaded('openssl')) die('skip openssl extension not available');
if (!function_exists('proc_open')) die('skip proc_open() not available');
?>
--INI--
allow_url_fopen=1
--FILE--
<?php
$server = stream_socket_server('tcp://127.0.0.1:0', $errno, $errstr);
$addr = stream_socket_get_name($server, false);

$clientCode = 'var_dump(@fopen("FTPS://' . $addr . '/secret", "r"));';

$php = getenv('TEST_PHP_EXECUTABLE');
/* -n drops the test INI, so load openssl again when it is a shared extension */
$ext = ini_get('extension_dir') . '/openssl.' . PHP_SHLIB_SUFFIX;
$client = proc_open(escapeshellarg($php) . ' -n'
    . (file_exists($ext) ? ' -d extension=' . escapeshellarg($ext) : '')
    . ' -r ' . escapeshellarg($clientCode),
    array(1 => array('pipe', 'w')), $pipes);

$conn = stream_socket_accept($server, 10);
fwrite($conn, "220 Ready\r\n");
$result = stream_get_line($conn, 8192, "\r\n");
fclose($conn);
fclose($server);

echo stream_get_contents($pipes[1]);
fclose($pipes[1]);
proc_close($client);
echo $result, "\n";
?>
--EXPECT--
bool(false)
AUTH TLS
