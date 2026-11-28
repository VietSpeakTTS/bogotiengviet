<?php
$faqs = db_faqs(lang());
$jsonld = [
    '@context' => 'https://schema.org',
    '@type' => 'FAQPage',
    'mainEntity' => array_map(fn($f) => [
        '@type' => 'Question', 'name' => $f['q'],
        'acceptedAnswer' => ['@type' => 'Answer', 'text' => $f['a']],
    ], $faqs),
];
?>
<section class="page-head">
  <div class="wrap narrow center">
    <h1><?= e(t('faq_title')) ?></h1>
    <p class="lead"><?= e(t('faq_sub')) ?></p>
  </div>
</section>
<div class="wrap narrow faq">
  <?php foreach ($faqs as $i => $f): ?>
    <details class="faq-item" id="q<?= $i + 1 ?>"<?= $i === 0 ? ' open' : '' ?>>
      <summary><h2><?= e($f['q']) ?></h2><?= icon('chevron', 'ico chev') ?></summary>
      <p><?= e($f['a']) ?></p>
    </details>
  <?php endforeach; ?>
</div>
<?php require __DIR__ . '/cta.php'; ?>
