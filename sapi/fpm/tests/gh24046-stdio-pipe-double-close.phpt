--TEST--
GH-24046 (FPM: worker stdio pipe fd closed twice when a child process outlives the worker)
--SKIPIF--
<?php include "skipif.inc"; ?>
--FILE--
<?php

include "include.inc";

$logfile = dirname(__FILE__).'/php-fpm.log.tmp';
$script = dirname(__FILE__).'/gh24046.tmp.php';
$port = 9000+PHP_INT_SIZE;

$cfg = <<<EOT
[global]
error_log = $logfile
[unconfined]
listen = 127.0.0.1:$port
pm = static
pm.max_children = 1
pm.max_requests = 1
catch_workers_output = yes
EOT;

file_put_contents($script, <<<'EOT'
<?php
/* dup() of the worker's stderr pipe that is inherited by the background process */
$stderr = fopen('php://stderr', 'a');
if (@fwrite($stderr, "log line\n") === false) {
    echo "write to stderr failed";
    exit;
}
if (isset($_GET['bg'])) {
    exec('sleep 3 > /dev/null 2>&1 &');
}
echo "ok";
EOT
);

$fpm = run_fpm($cfg, $tail);
if (is_resource($fpm)) {
    fpm_display_log($tail, 2);
    /* The worker exits after this request while the background process still holds
     * its stderr pipe open. The replacement worker gets the same pipe fd numbers. */
    $resp = run_request('127.0.0.1', $port, $script, 'bg=1');
    var_dump(strpos($resp, "\r\n\r\nok") !== false);
    /* Wait for the postponed free of the exited worker. */
    usleep(1500000);
    $resp = run_request('127.0.0.1', $port, $script);
    var_dump(strpos($resp, "\r\n\r\nok") !== false);

    proc_terminate($fpm);
    $log = stream_get_contents($tail);
    fclose($tail);
    proc_close($fpm);
    if (preg_match('/unable to (remove|read)/', $log)) {
        echo "ERROR: unexpected message in the log\n", $log;
    }
    /* The background process also inherits the listening socket: wait until it is
     * gone, otherwise the next FPM test cannot bind the same port. */
    for ($i = 0; $i < 50; $i++) {
        $socket = @stream_socket_server("tcp://127.0.0.1:$port");
        if ($socket) {
            fclose($socket);
            break;
        }
        usleep(100000);
    }
}

?>
Done
--EXPECTF--
[%d-%s-%d %d:%d:%d] NOTICE: fpm is running, pid %d
[%d-%s-%d %d:%d:%d] NOTICE: ready to handle connections
bool(true)
bool(true)
Done
--CLEAN--
<?php
    @unlink(dirname(__FILE__).'/php-fpm.log.tmp');
    @unlink(dirname(__FILE__).'/gh24046.tmp.php');
?>
