// 운행 기록의 박스를 좌우로 넘긴다: 탭, 화살표 버튼, 끌기, 탭 위에서 좌우 화살표 키.
(() => {
  "use strict";

  const slider = document.getElementById("history-slider");
  if (!slider) return;
  const view = slider.querySelector(".slider-view");
  const track = slider.querySelector(".slider-track");
  const slides = [...track.children];
  const tabs = [...slider.querySelectorAll("[role=tab]")];
  const prev = document.getElementById("slider-prev");
  const next = document.getElementById("slider-next");

  const DRAG_START_PX = 8;
  const SWIPE_RATIO = 0.18;
  let index = 0;
  let drag = null;
  let blockClick = false;

  function go(target, focusTab = false) {
    index = Math.min(slides.length - 1, Math.max(0, target));
    track.style.transform = `translateX(${-index * 100}%)`;
    slides.forEach((slide, i) => {
      slide.inert = i !== index;
    });
    tabs.forEach((tab, i) => {
      tab.setAttribute("aria-selected", String(i === index));
      tab.tabIndex = i === index ? 0 : -1;
    });
    prev.disabled = index === 0;
    next.disabled = index === slides.length - 1;
    if (focusTab) tabs[index].focus();
  }

  tabs.forEach((tab, i) => tab.addEventListener("click", () => go(i)));
  prev.addEventListener("click", () => {
    go(index - 1);
    if (prev.disabled) next.focus();
  });
  next.addEventListener("click", () => {
    go(index + 1);
    if (next.disabled) prev.focus();
  });
  slider.querySelector("[role=tablist]").addEventListener("keydown", (event) => {
    const targets = { ArrowLeft: index - 1, ArrowRight: index + 1, Home: 0, End: slides.length - 1 };
    if (!(event.key in targets)) return;
    event.preventDefault();
    go(targets[event.key], true);
  });

  view.addEventListener("pointerdown", (event) => {
    blockClick = false;
    if (!event.isPrimary || event.button !== 0) return;
    // 터치로 그래프를 문지를 때는 값 확인이 우선이다. 표는 세로로 스크롤한다.
    if (event.pointerType !== "mouse" && event.target.closest(".tilt-plot")) return;
    if (event.target.closest(".tilt-table-scroll")) return;
    drag = { id: event.pointerId, x: event.clientX, y: event.clientY, moving: false };
  });

  view.addEventListener("pointermove", (event) => {
    if (!drag || event.pointerId !== drag.id) return;
    const dx = event.clientX - drag.x;
    const dy = event.clientY - drag.y;
    if (!drag.moving) {
      if (Math.abs(dx) < DRAG_START_PX || Math.abs(dx) < Math.abs(dy)) return;
      drag.moving = true;
      view.setPointerCapture(event.pointerId);
      slider.classList.add("is-dragging");
    }
    // 양 끝에서는 덜 움직여 더 넘길 박스가 없음을 알린다.
    const atEdge = (index === 0 && dx > 0) || (index === slides.length - 1 && dx < 0);
    track.style.transform = `translateX(calc(${-index * 100}% + ${atEdge ? dx / 4 : dx}px))`;
  });

  function endDrag(event, cancelled) {
    if (!drag || event.pointerId !== drag.id) return;
    const { moving, x } = drag;
    drag = null;
    if (!moving) return;
    slider.classList.remove("is-dragging");
    blockClick = true;
    const dx = event.clientX - x;
    const passed = !cancelled && Math.abs(dx) > view.clientWidth * SWIPE_RATIO;
    go(index + (passed ? -Math.sign(dx) : 0));
  }

  view.addEventListener("pointerup", (event) => endDrag(event, false));
  view.addEventListener("pointercancel", (event) => endDrag(event, true));
  // 끌고 난 뒤의 클릭이 박스 안의 버튼을 누르지 않게 한다.
  view.addEventListener(
    "click",
    (event) => {
      if (!blockClick) return;
      blockClick = false;
      event.preventDefault();
      event.stopPropagation();
    },
    true
  );

  go(0);
})();
