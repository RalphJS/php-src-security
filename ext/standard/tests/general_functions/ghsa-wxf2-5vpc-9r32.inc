<?php
/* Inputs that hide shell syntax in valid GBK characters */
function ghsa_wxf2_inputs()
{
    return array(
        "a\x81|printf INJECTED",
        "a\x81`printf INJECTED`",
        "a\x95\x5c;printf INJECTED",
        "a\x95\x5c\xb5\x7c",
        /* The same inside quoted strings */
        "'a\x81|printf INJECTED'",
        "\"a\x81`printf INJECTED`\x95\x5c\"",
    );
}

function ghsa_wxf2_hex_args($m)
{
    return '[' . bin2hex($m[1]) . ']';
}

/* Run a command with bash in the given locale. proc_open() has no argv form
 * in PHP 5, so the command is read from a file to keep it out of /bin/sh. */
function ghsa_wxf2_bash($cmd, $locale)
{
    $file = tempnam(sys_get_temp_dir(), 'ghsa-wxf2');
    file_put_contents($file, $cmd);
    $proc = proc_open('exec /bin/bash ' . $file, array(1 => array('pipe', 'w')), $pipes, null, array('LC_ALL' => $locale));
    $out = stream_get_contents($pipes[1]);
    fclose($pipes[1]);
    $status = proc_close($proc);
    unlink($file);
    return array($out, $status);
}

/* Print the escaped command and each argument the shell passed to printf */
function ghsa_wxf2_run($exec)
{
    foreach (ghsa_wxf2_inputs() as $input) {
        $escaped = escapeshellcmd($input);
        echo bin2hex($input), " -> ", bin2hex($escaped), "\n";
        $out = (string) call_user_func($exec, "printf '[%s]' " . $escaped);
        echo "  args: ", preg_replace_callback('/\[([^]]*)\]/', 'ghsa_wxf2_hex_args', $out), "\n";
    }
}
