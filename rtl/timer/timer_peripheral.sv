module timer_peripheral (
    input logic clk, input logic reset, input logic req, input logic write_enable,
    input logic [7:0] address, input logic [31:0] write_data,
    output logic [31:0] read_data, output logic ready, output logic error, output logic irq
);
    `include "timer_regs.svh"

    logic [31:0] counter;
    logic [31:0] compare_value;
    logic enabled;
    logic irq_status;

    always_comb begin
        ready = req;
        error = 1'b0;
        read_data = 32'b0;
        if (req) begin
            if (address[1:0] != 2'b00) error = 1'b1;
            else begin
                case (address)
                    timer_CONTROL_OFFSET: read_data = {31'b0, enabled};
                    timer_COUNTER_OFFSET: read_data = counter;
                    timer_COMPARE_OFFSET: read_data = compare_value;
                    timer_IRQ_STATUS_OFFSET: read_data = {31'b0, irq_status};
                    default: error = 1'b1;
                endcase
                if (write_enable && address != timer_CONTROL_OFFSET && address != timer_COMPARE_OFFSET && address != timer_IRQ_STATUS_OFFSET) error = 1'b1;
            end
        end
    end

    always_ff @(posedge clk) begin
        if (reset) begin
            counter <= 32'b0;
            compare_value <= 32'b0;
            enabled <= 1'b0;
            irq_status <= 1'b0;
        end else begin
            if (req && ready && !error && write_enable) begin
                case (address)
                    timer_CONTROL_OFFSET: enabled <= (write_data & timer_CONTROL_ENABLE_MASK) != 0;
                    timer_COMPARE_OFFSET: compare_value <= write_data;
                    timer_IRQ_STATUS_OFFSET: irq_status <= irq_status & ~((write_data & timer_IRQ_STATUS_PENDING_MASK) != 0);
                    default: begin end
                endcase
            end
            if (enabled) begin
                counter <= counter + 1'b1;
                if (counter == compare_value) irq_status <= 1'b1;
            end
        end
    end

    assign irq = irq_status;
endmodule
