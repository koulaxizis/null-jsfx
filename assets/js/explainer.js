// Rack "How it works" (/rack/, tools/product_pages.py rack_explainer()): the step that crosses the
// middle of the screen sets data-step on the figure, and assets/css/style.css lights the parts
// (data-part) that the step describes. Without this script the whole figure stays lit.
(() => {
    const figure = document.querySelector('[data-rx]');
    const list = document.querySelector('.rx-steps');
    if (!figure || !list || !('IntersectionObserver' in window)) return;
    const steps = [...list.querySelectorAll('.rx-step')];
    const show = (step) => {
        if (step) figure.dataset.step = step.dataset.step; else delete figure.dataset.step;
        steps.forEach((s) => s.classList.toggle('is-on', s === step));
    };
    list.dataset.live = '';
    const middle = new IntersectionObserver((entries) => {
        entries.forEach((e) => { if (e.isIntersecting) show(e.target); });
    }, { rootMargin: '-45% 0px -45% 0px' });
    steps.forEach((s) => middle.observe(s));
    // once the steps leave the screen, the whole figure is lit again
    new IntersectionObserver(([e]) => { if (!e.isIntersecting) show(null); }).observe(list);
})();
