// 한 페이지 안에서 대시보드와 운행 기록을 전환한다. 페이지를 옮기지 않아 BLE 연결이 유지된다.
(() => {
  "use strict";

  const TITLES = { dashboard: "운행 대시보드", history: "운행 기록" };
  const links = document.querySelectorAll("[data-view]");

  function show() {
    const name = location.hash.slice(1) in TITLES ? location.hash.slice(1) : "dashboard";
    for (const key of Object.keys(TITLES)) document.getElementById(`view-${key}`).hidden = key !== name;
    for (const link of links) {
      const active = link.dataset.view === name;
      link.classList.toggle("active", active);
      if (active) link.setAttribute("aria-current", "page");
      else link.removeAttribute("aria-current");
    }
    document.title = `Smart Delivery | ${TITLES[name]}`;
    window.scrollTo(0, 0);
    window.dispatchEvent(new CustomEvent("view-change", { detail: name }));
  }

  window.addEventListener("hashchange", show);
  show();
})();
