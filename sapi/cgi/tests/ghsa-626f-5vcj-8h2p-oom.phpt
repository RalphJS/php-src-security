--TEST--
GHSA-626f-5vcj-8h2p (request temp files are removed when the memory limit ends the process)
--SKIPIF--
<?php include "skipif.inc"; ?>
--FILE--
<?php
include "include.inc";

$php = get_cgi_path();
$base = sys_get_temp_dir() . '/cgi-ghsa-626f-5vcj-8h2p-' . getmypid();
$uploadDir = "$base-upload";
$script = "$base.php";
$bodyFile = "$base.body";
@mkdir($uploadDir);
file_put_contents($script, '<?php echo "script ran\n";');

/* The body is read from a file so that the child can exit without the
 * parent writing into a closed pipe */
function run_cgi($php, $script, $uploadDir, $bodyFile, $contentType, $body) {
    file_put_contents($bodyFile, $body);
    $env = array(
        "REDIRECT_STATUS" => "1",
        "GATEWAY_INTERFACE" => "CGI/1.1",
        "REQUEST_METHOD" => "POST",
        "SCRIPT_FILENAME" => $script,
        "CONTENT_TYPE" => $contentType,
        "CONTENT_LENGTH" => (string) strlen($body),
        "PATH" => getenv("PATH"),
    );
    $p = proc_open(
        escapeshellarg($php) . " -n -d memory_limit=3M -d post_max_size=32M"
            . " -d file_uploads=1 -d upload_tmp_dir=" . escapeshellarg($uploadDir),
        array(0 => array("file", $bodyFile, "r"), 1 => array("pipe", "w"), 2 => array("pipe", "w")),
        $pipes,
        null,
        $env
    );
    $out = stream_get_contents($pipes[1]);
    $err = stream_get_contents($pipes[2]);
    fclose($pipes[1]);
    fclose($pipes[2]);
    proc_close($p);
    echo strpos($out, "script ran") !== false ? "script ran\n" : "script did not run\n";
    echo strpos($err . $out, "Allowed memory size") !== false ? "memory limit hit\n" : "no memory limit error\n";
}

echo "Uploaded file, then a field larger than memory_limit\n";
$body = "--B\r\nContent-Disposition: form-data; name=\"f\"; filename=\"f.txt\"\r\n\r\nuploaded\r\n"
    . "--B\r\nContent-Disposition: form-data; name=\"big\"\r\n\r\n" . str_repeat("A", 8 << 20) . "\r\n"
    . "--B--\r\n";
run_cgi($php, $script, $uploadDir, $bodyFile, "multipart/form-data; boundary=B", $body);
var_dump(glob("$uploadDir/*"));

echo "Urlencoded body spilled to a temporary file, larger than memory_limit\n";
run_cgi($php, $script, $uploadDir, $bodyFile, "application/x-www-form-urlencoded", "a=" . str_repeat("A", 8 << 20));
var_dump(glob("$uploadDir/*"));
?>
--CLEAN--
<?php
$base = sys_get_temp_dir() . '/cgi-ghsa-626f-5vcj-8h2p-';
foreach (glob("$base*-upload/*") ?: array() as $file) {
    @unlink($file);
}
foreach (glob("$base*-upload") ?: array() as $dir) {
    @rmdir($dir);
}
foreach (glob("$base*") ?: array() as $file) {
    @unlink($file);
}
?>
--EXPECT--
Uploaded file, then a field larger than memory_limit
script did not run
memory limit hit
array(0) {
}
Urlencoded body spilled to a temporary file, larger than memory_limit
script did not run
memory limit hit
array(0) {
}
