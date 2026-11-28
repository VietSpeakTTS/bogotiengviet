<?php
$L = lang();
$d = download_info();
$dlHref = $d['exists'] ? $d['url'] . '?l=' . $L : url(page_path($L, 'download'));
$features = db_sections($L, 'features');
$gallery = [
    'overview' => 'shot_overview', 'typing' => 'shot_typing', 'learn' => 'shot_learn', 'learn-style' => 'shot_learn_style',
    'macros' => 'shot_macros', 'apps' => 'shot_apps', 'settings' => 'shot_settings', 'settings-capture' => 'shot_settings_capture',
    'settings-speech' => 'shot_settings_speech', 'settings-convert' => 'shot_settings_convert',
];
?>
<section class="hero">
  <div class="wrap narrow center">
    <p class="kicker"><?= e(t('hero_kicker')) ?></p>
    <h1><span><?= e(t('hero_title_1')) ?></span> <span><?= e(t('hero_title_2')) ?></span></h1>
    <p class="lead"><?= e(t('hero_sub')) ?></p>
    <div class="cta">
      <a class="btn btn-primary btn-lg" href="<?= e($dlHref) ?>"><?= icon('download') ?><?= e(t('cta_download')) ?></a>
      <a class="btn btn-ghost btn-lg" href="<?= e(url(page_path($L, 'guide'))) ?>"><?= e(t('cta_guide')) ?></a>
    </div>
    <p class="cta-meta"><?= e(t('cta_meta', ['version' => cfg('version'), 'size' => $d['size'] ?: '~3 MB'])) ?></p>
  </div>
  <figure class="wrap hero-shot">
    <img src="<?= e(url('assets/img/app/overview.png')) ?>" width="1300" height="875" alt="<?= e(cfg('product_name') . ' — ' . t('shot_overview')) ?>" fetchpriority="high">
    <figcaption><?= e(t('hero_caption')) ?></figcaption>
  </figure>
</section>

<section class="block">
  <div class="wrap">
    <div class="section-head center">
      <h2><?= e(t('home_feat_title')) ?></h2>
      <p><?= e(t('home_feat_sub')) ?></p>
    </div>
    <div class="card-grid">
      <?php foreach ($features as $f): ?>
        <a class="card" href="<?= e(url(page_path($L, 'features')) . '#' . $f['slug']) ?>">
          <span class="card-ico"><?= icon($f['icon']) ?></span>
          <h3><?= e($f['title']) ?></h3>
          <p><?= e($f['summary']) ?></p>
        </a>
      <?php endforeach; ?>
    </div>
    <p class="center more"><a class="link-arrow" href="<?= e(url(page_path($L, 'features'))) ?>"><?= e(t('home_feat_more')) ?><?= icon('arrow') ?></a></p>
  </div>
</section>

<section class="block split">
  <div class="wrap split-in">
    <div class="split-text">
      <p class="kicker-sm"><?= e(t('shot_kicker')) ?></p>
      <h2><?= e(t('shot_title_1')) ?><br><?= e(t('shot_title_2')) ?></h2>
      <p><?= e(t('shot_desc')) ?></p>
      <p><a class="link-arrow" href="<?= e(url(page_path($L, 'guide')) . '#chup-man-hinh') ?>"><?= e(t('shot_more')) ?><?= icon('arrow') ?></a></p>
    </div>
    <figure class="split-media">
      <img src="<?= e(url('assets/img/app/capture.png')) ?>" width="1540" height="650" loading="lazy" alt="<?= e(t('shot_kicker') . ' — ' . t('mock_pixel')) ?>">
    </figure>
  </div>
</section>

<section class="block gallery" id="gallery">
  <div class="wrap">
    <div class="section-head center">
      <h2><?= e(t('gallery_title')) ?></h2>
      <p><?= e(t('gallery_sub')) ?></p>
    </div>
    <div class="gallery-tabs" role="tablist">
      <?php $i = 0; foreach ($gallery as $img => $key): ?>
        <button type="button" role="tab" aria-selected="<?= $i === 0 ? 'true' : 'false' ?>" data-src="<?= e(url("assets/img/app/$img.png")) ?>" data-alt="<?= e(t($key)) ?>"><?= e(t($key)) ?></button>
      <?php $i++; endforeach; ?>
    </div>
    <figure class="gallery-view">
      <img id="gallery-img" src="<?= e(url('assets/img/app/overview.png')) ?>" width="1300" height="875" loading="lazy" alt="<?= e(t('shot_overview')) ?>">
    </figure>
  </div>
</section>

<section class="block privacy">
  <div class="wrap narrow center">
    <span class="privacy-ico"><?= icon('shield') ?></span>
    <h2><?= e(t('privacy_title')) ?></h2>
    <p><?= e(t('privacy_text')) ?></p>
  </div>
</section>

<section class="block start">
  <div class="wrap narrow center">
    <h2 class="big"><?= e(t('start_title')) ?></h2>
    <p class="lead"><?= e(t('start_sub')) ?></p>
    <div class="cta links">
      <a class="link-red" href="<?= e(url(page_path($L, 'install'))) ?>"><?= e(t('start_install')) ?></a>
      <a class="link-plain" href="<?= e(url(page_path($L, 'faq'))) ?>"><?= e(t('start_faq')) ?></a>
    </div>
  </div>
</section>
