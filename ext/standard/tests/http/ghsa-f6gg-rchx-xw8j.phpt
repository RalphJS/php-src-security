--TEST--
GHSA-f6gg-rchx-xw8j: mixed-case HTTPS URLs must use TLS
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

$clientCode = '$context = stream_context_create(array('
    . '"http" => array("method" => "POST", "content" => "opensec-sensitive-body", "header" => "X-Opensec-Request: validation\r\n", "timeout" => 5),'
    . '"ssl" => array("verify_peer" => false, "verify_peer_name" => false)));'
    . 'var_dump(@file_get_contents("HTTPS://alice:secret@' . $addr . '/secret", false, $context));';

$php = getenv('TEST_PHP_EXECUTABLE');
/* -n drops the test INI, so load openssl again when it is a shared extension */
$ext = ini_get('extension_dir') . '/openssl.' . PHP_SHLIB_SUFFIX;
$client = proc_open(escapeshellarg($php) . ' -n'
    . (file_exists($ext) ? ' -d extension=' . escapeshellarg($ext) : '')
    . ' -r ' . escapeshellarg($clientCode),
    array(1 => array('pipe', 'w')), $pipes);

$conn = stream_socket_accept($server, 10);
$request = fread($conn, 1);

if ($request === "\x16") {
    $result = 'TLS';
} else {
    stream_set_timeout($conn, 2);
    $request .= fread($conn, 8192);
    $result = strpos($request, 'Authorization: Basic ') !== false
        ? 'plaintext credentials'
        : 'unexpected plaintext request';
}
fclose($conn);
fclose($server);

echo stream_get_contents($pipes[1]);
fclose($pipes[1]);
proc_close($client);
echo $result, "\n";
?>
--EXPECT--
bool(false)
TLS
