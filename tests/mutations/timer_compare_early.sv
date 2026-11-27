module timer_compare_early (
    input logic clk, input logic reset, input logic req, input logic write_enable,
    input logic [7:0] address, input logic [31:0] write_data,
    output logic [31:0] read_data, output logic ready, output logic error, output logic irq
);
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
            else case (address)
                8'h00: read_data = {31'b0, enabled};
                8'h04: read_data = counter;
                8'h08: read_data = compare_value;
                8'h0c: read_data = {31'b0, irq_status};
                default: error = 1'b1;
            endcase
            if (write_enable && address != 8'h00 && address != 8'h08 && address != 8'h0c) error = 1'b1;
        end
    end
    always_ff @(posedge clk) begin
        if (reset) begin
            counter <= 0;
            compare_value <= 0;
            enabled <= 0;
            irq_status <= 0;
        end else begin
            if (req && ready && !error && write_enable) begin
                case (address)
                    8'h00: enabled <= write_data[0];
                    8'h08: compare_value <= write_data;
                    8'h0c: irq_status <= irq_status & ~write_data[0];
                    default: begin end
                endcase
            end
            if (enabled) begin
                counter <= counter + 1'b1;
                // Intentional fixture defect: the event is asserted one clock early.
                if (counter + 1'b1 == compare_value) irq_status <= 1'b1;
            end
        end
    end
    assign irq = irq_status;
endmodule
