--TEST--
FPM: GHSA-3mg3-cr28-46gc - status xss via request method, auth user and script filename
--SKIPIF--
<?php include "skipif.inc"; ?>
--FILE--
<?php

include "include.inc";
require_once "fcgi.inc";

$logfile = dirname(__FILE__).'/php-fpm.log.tmp';
$port = 9000+PHP_INT_SIZE;

$cfg = <<<EOT
[global]
error_log = $logfile
[unconfined]
listen = 127.0.0.1:$port
pm = static
pm.max_children = 3
pm.status_path = /status
catch_workers_output = yes
EOT;

$uri = '/ghsa-3mg3-cr28-46gc-<svg>.php';
$scriptFilename = dirname(__FILE__) . $uri;
file_put_contents($scriptFilename, "<?php\nusleep(300000);\n");

$fpm = run_fpm($cfg, $tail);
if (is_resource($fpm)) {
    fpm_display_log($tail, 2);

    /* keep a slow request in flight while the status page is read */
    $client = new Adoy\FastCGI\Client('127.0.0.1', $port);
    $id = $client->async_request(array(
        'GATEWAY_INTERFACE'  => 'FastCGI/1.0',
        'REQUEST_METHOD'     => '<svg>',
        'SCRIPT_FILENAME'    => $scriptFilename,
        'SCRIPT_NAME'        => $uri,
        'REQUEST_URI'        => $uri,
        'DOCUMENT_URI'       => $uri,
        'QUERY_STRING'       => '',
        'HTTP_AUTHORIZATION' => 'Basic ' . base64_encode('"<svg onload=x>:x'),
        'SERVER_SOFTWARE'    => 'php/fcgiclient',
        'REMOTE_ADDR'        => '127.0.0.1',
        'REMOTE_PORT'        => '9985',
        'SERVER_ADDR'        => '127.0.0.1',
        'SERVER_PORT'        => '80',
        'SERVER_NAME'        => php_uname('n'),
        'SERVER_PROTOCOL'    => 'HTTP/1.1',
        'CONTENT_TYPE'       => '',
        'CONTENT_LENGTH'     => 0,
    ), false);
    usleep(100000);

    $html = run_request('127.0.0.1', $port, '/status', 'full&html');
    var_dump(strpos($html, '<svg'));
    var_dump(substr_count($html, '&lt;svg'));

    $client->wait_for_response($id);

    proc_terminate($fpm);
    stream_get_contents($tail);
    fclose($tail);
    proc_close($fpm);
}

?>
Done
--EXPECTF--
[%d-%s-%d %d:%d:%d] NOTICE: fpm is running, pid %d
[%d-%s-%d %d:%d:%d] NOTICE: ready to handle connections
bool(false)
int(4)
Done
--CLEAN--
<?php
@unlink(dirname(__FILE__).'/php-fpm.log.tmp');
@unlink(dirname(__FILE__).'/ghsa-3mg3-cr28-46gc-<svg>.php');
?>
