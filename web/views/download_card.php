<?php $d = download_info(); ?>
<div class="dl-card">
  <div class="dl-head">
    <?= logo_mark('logo-mark lg') ?>
    <div>
      <p class="dl-name"><?= e(cfg('product_name')) ?></p>
      <p class="dl-ver"><?= e(t('download_version')) ?> <?= e(cfg('version')) ?></p>
    </div>
    <?php if ($d['exists']): ?>
      <a class="btn btn-primary btn-lg" href="<?= e($d['url'] . '?l=' . lang()) ?>"><?= icon('download') ?><?= e(t('download_btn')) ?></a>
    <?php endif; ?>
  </div>
  <?php if ($d['exists']): ?>
    <dl class="dl-meta">
      <div><dt><?= e(t('download_file')) ?></dt><dd><code><?= e($d['file']) ?></code></dd></div>
      <div><dt><?= e(t('download_size')) ?></dt><dd><?= e($d['size']) ?></dd></div>
      <div><dt><?= e(t('download_req')) ?></dt><dd><?= e(t('download_req_val')) ?></dd></div>
      <div class="wide"><dt><?= e(t('download_sha')) ?></dt><dd><code class="sha"><?= e($d['sha256']) ?></code></dd></div>
    </dl>
    <p class="dl-note"><?= icon('shield') ?><span><?= e(t('download_note')) ?></span></p>
  <?php else: ?>
    <p class="dl-note"><?= e(t('download_unavailable')) ?></p>
  <?php endif; ?>
</div>
<div class="dl-card src-card">
  <div class="dl-head">
    <span class="src-ico"><?= icon('code') ?></span>
    <div>
      <p class="dl-name"><?= e(t('source_title')) ?></p>
      <p class="dl-ver"><?= e(t('source_desc')) ?></p>
    </div>
    <div class="src-actions">
      <a class="btn btn-sm btn-outline" href="<?= e(cfg('source_url')) ?>" rel="noopener" target="_blank"><?= icon('code') ?><?= e(t('source_github')) ?></a>
      <a class="btn btn-sm btn-outline" href="<?= e(cfg('source_zip')) ?>" rel="noopener"><?= icon('download') ?><?= e(t('source_zip')) ?></a>
    </div>
  </div>
</div>
