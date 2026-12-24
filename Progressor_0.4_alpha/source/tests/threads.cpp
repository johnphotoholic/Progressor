// audio thread against screen thread
#include <clap/clap.h>
#include <sample_screen.h>
#include <atomic>
#include <cstdio>
#include <dlfcn.h>
#include <thread>
#include <vector>
int main(int, char** a) {
    auto* e = static_cast<const clap_plugin_entry_t*>(dlsym(dlopen(a[1], RTLD_NOW), "clap_entry")); e->init(a[1]);
    static clap_host_t h {CLAP_VERSION_INIT, nullptr, "", "", "", "", [](const clap_host_t*, const char*) -> const void* { return nullptr; }, [](const clap_host_t*) {}, [](const clap_host_t*) {}, [](const clap_host_t*) {}};
    auto* f = static_cast<const clap_plugin_factory_t*>(e->get_factory(CLAP_PLUGIN_FACTORY_ID)); auto* p = f->create_plugin(f, &h, "yourmind.progressor"); p->init(p); p->activate(p, 48000, 1, 128);
    auto* s = static_cast<const sample_screen_t*>(p->get_extension(p, SAMPLE_SCREEN_CLAP)); std::atomic<bool> end {false}; long balance = 0;
    std::thread audio([&] { static clap_event_note_t n {}; bool down = false; long on = 0; clap_output_events_t o {&on, [](const clap_output_events_t* o, const clap_event_header_t* e) { *static_cast<long*>(o->ctx) += e->type == CLAP_EVENT_NOTE_ON ? 1 : -1; return true; }};
        clap_input_events_t in {nullptr, [](const clap_input_events_t*) -> uint32_t { return 1; }, [](const clap_input_events_t*, uint32_t) -> const clap_event_header_t* { return &n.header; }};
        clap_process_t pr {}; pr.frames_count = 128; pr.out_events = &o; int i = 0; while (!end) { pr.in_events = nullptr; if (++i % 50 == 0) { down = !down; n.header = {sizeof n, 3, 0, uint16_t(down ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0}; n.key = int16_t(36 + i / 100 % 16); n.velocity = 1; pr.in_events = &in; } p->process(p, &pr); }
        p->stop_processing(p); pr.in_events = nullptr; p->process(p, &pr); balance = on; });
    std::vector<uint32_t> px(320 * 240); sample_screen_frame_t fr {}; fr.pixels = px.data(); fr.width = 320; fr.height = 218; fr.stride = 320; unsigned r = 1;
    for (int i = 0; i < 20000; ++i) { r = r * 1103515245 + 12345; sample_screen_input_t in {(r >> 16) % 5, (r >> 20) & 1 ? 1 : -1, (r >> 22) % 4 == 0}; s->input(p, &in); if (i % 8 == 0) s->draw(p, &fr); }
    end = true; audio.join(); p->destroy(p); std::printf("stuck notes %ld\n", balance); return balance != 0;
}
