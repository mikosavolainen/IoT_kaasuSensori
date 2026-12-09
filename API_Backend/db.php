<?php

// Salasanat ja tiedot vaihdettu!
$host = 'localhost';
$db   = 'oh3cyt_iot';
$user = 'api_user';
$pass = 'Salasana7';
$port = '3307';
$charset = 'utf8mb4';

$dsn = "mysql:host=$host;port=$port;dbname=$db;charset=$charset";
$options = [
    PDO::ATTR_ERRMODE            => PDO::ERRMODE_EXCEPTION,
    PDO::ATTR_DEFAULT_FETCH_MODE => PDO::FETCH_ASSOC,
    PDO::ATTR_EMULATE_PREPARES   => false,
];

try {
    $pdo = new PDO($dsn, $user, $pass, $options);
} catch (\PDOException $e) {
    http_response_code(500);
    echo json_encode(["error" => "Tietokantayhteys epäonnistui: " . $e->getMessage()]);
    exit;
}
?>