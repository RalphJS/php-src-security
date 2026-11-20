--TEST--
GHSA-gr4f-wgx5-jpfv: DATEG(tzcache) use-after-free
--CREDITS--
Sebastian Bergmann
--GET--
a=1&b=2
--SKIPIF--
<?php if (!extension_loaded('session')) die('skip session extension not available'); ?>
--INI--
error_log="{PWD}/GHSA-gr4f-wgx5-jpfv.log"
log_errors=1
display_startup_errors=1
max_input_vars=1
--FILE--
<?php
echo "Hello world\n";
?>
--EXPECTF--
Warning: Unknown: Input variables exceeded 1. To increase the limit change max_input_vars in php.ini. in Unknown on line 0
Hello world
--CLEAN--
<?php @unlink(__DIR__ . '/GHSA-gr4f-wgx5-jpfv.log'); ?>
