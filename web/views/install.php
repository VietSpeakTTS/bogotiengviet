<?php
$docPage = 'install';
$docTitle = t('install_title');
$docSub = t('install_sub');
$docImages = ['chon-bo-go' => ['overview.png', 1300, 875]];
ob_start();
require __DIR__ . '/download_card.php';
$docTop = ob_get_clean();
require __DIR__ . '/doc.php';
