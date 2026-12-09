<?php
header('Content-Type: application/json');
header('Access-Control-Allow-Origin: *');
header('Access-Control-Allow-Methods: GET, POST, OPTIONS');
header('Access-Control-Allow-Headers: Content-Type, X-API-Key');


if ($_SERVER['REQUEST_METHOD'] === 'OPTIONS') {
    http_response_code(200);
    exit;
}

require_once 'db.php';

$method = $_SERVER['REQUEST_METHOD'];

if ($method === 'POST') {
    $SECRET_TOKEN = "TÄHÄNSalainenAPI_Avain_heh";
    
    $headers = getallheaders();
    $token = '';
    foreach ($headers as $key => $val) {
        if (strcasecmp($key, 'X-API-Key') === 0) {
            $token = $val;
            break;
        }
    }
    if (!$token) {
        $token = $_POST['api_key'] ?? '';
    }

    if ($token !== $SECRET_TOKEN) {
        http_response_code(401);
        echo json_encode(["error" => "Luvaton pääsy (Unauthorized) - Väärä tai puuttuva API-avain"]);
        exit;
    }

    $input = json_decode(file_get_contents('php://input'), true);
    $temperature = $input['temperature'] ?? $_POST['temperature'] ?? null;
    $humidity = $input['humidity'] ?? $_POST['humidity'] ?? null;
    $gas_value = $input['gas_value'] ?? $_POST['gas_value'] ?? null;

    if ($temperature !== null && $humidity !== null && $gas_value !== null) {
        $stmt = $pdo->prepare("INSERT INTO sensor_data (temperature, humidity, gas_value) VALUES (?, ?, ?)");
        $stmt->execute([$temperature, $humidity, $gas_value]);
        
        http_response_code(201);
        echo json_encode(["status" => "success", "message" => "Data tallennettu onnistuneesti tietokantaan"]);
    } else {
        http_response_code(400);
        echo json_encode(["error" => "Virheellinen tai puutteellinen data"]);
    }

} elseif ($method === 'GET') {
    $limit = isset($_GET['limit']) ? (int)$_GET['limit'] : 50;
    if ($limit > 200) $limit = 200; // Turvaraja

    $stmt = $pdo->prepare("SELECT temperature, humidity, gas_value, created_at FROM sensor_data ORDER BY id DESC LIMIT ?");
    $stmt->bindValue(1, $limit, PDO::PARAM_INT);
    $stmt->execute();
    $data = $stmt->fetchAll();

    echo json_encode($data);

} else {
    http_response_code(405);
    echo json_encode(["error" => "Method Not Allowed"]);
}
?>
