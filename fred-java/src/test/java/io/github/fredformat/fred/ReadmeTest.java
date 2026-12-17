package io.github.fredformat.fred;

import java.time.OffsetDateTime;
import java.util.List;

import com.fasterxml.jackson.annotation.JsonSubTypes;
import com.fasterxml.jackson.annotation.JsonSubTypes.Type;
import com.fasterxml.jackson.annotation.JsonTypeInfo;
import com.fasterxml.jackson.annotation.JsonTypeInfo.Id;
import com.fasterxml.jackson.annotation.JsonTypeName;
import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.assertEquals;

/** The example of the README. */
class ReadmeTest
{
    record Service(String name, OffsetDateTime started, List<Event> events) { }

    @JsonTypeInfo(use = Id.NAME)
    @JsonSubTypes({@Type(Started.class), @Type(Failed.class)})
    interface Event { }

    @JsonTypeName("started") record Started() implements Event { }
    @JsonTypeName("failed") record Failed(int code) implements Event { }

    @Test
    void example() {
        FredMapper mapper = FredMapper.shared();
        Service service = mapper.readValue("""
                {
                  name: "api"
                  started: 2026-12-11T03:00:00Z     // a date, without quotes
                  events: [.started, failed {code: 0xFF}]
                }
                """, Service.class);
        assertEquals("Service[name=api, started=2026-12-11T03:00Z, events=[Started[], Failed[code=255]]]",
                service.toString());
        assertEquals("{\"name\":\"api\",\"started\":2026-12-11T03:00:00Z,"
                + "\"events\":[started {},failed {\"code\":255}]}", mapper.writeValueAsString(service));
    }
}
